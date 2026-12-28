#pragma once

#include "tui/input/key-parser.h"      // KeyParser
#include "tui/input/key.h"             // KeyEvent / MouseEvent
#include "tui/render/ansi-emitter.h"   // ColorTier
#include "tui/render/cell-buffer.h"    // CellBuffer
#include "tui/terminal/ansi-tty.h"     // TuiAnsiTty

#include <QByteArray>
#include <QObject>
#include <QSize>
#include <QTimer>

#include <memory>

// Resolved hardware-cursor state for one frame. Built by the Screen from its
// focused TuiItem (cursorInfoForFocused) and passed to present(); decouples the
// Terminal from the scene graph (it never sees a TuiItem). {visible=false}
// => present() emits "\x1b[?25l" (hide) for the frame.
struct TuiCursorInfo {
    bool visible = false;
    int  col = 0;     // buffer-local column, 0-based
    int  row = 0;     // buffer-local row, 0-based
    int  shape = 0;   // DECSCUSR shape code
};

struct TuiTerminalConfig {
    enum Placement { Fullscreen, InlineBottom };
    Placement placement = Fullscreen;
};

// TuiTerminal — the cell-display layer of the terminal abstraction
// (plans/011-tui-terminal-abstraction.md §2.2). Owns the front/back CellBuffers,
// the ColorTier, the KeyParser + escape timer, lastOutput/everRendered/diff
// flags, and the diff/full-emit + cursor + tty-write pipeline. Slice A moved
// the byte I/O into TuiAnsiTty; this layer sits above it: bytes->events
// (parses keystrokes, emits keyEvent/mouseEvent/interrupted) and cells->ANSI
// (present/log). The Screen paints into buffer(), then calls present() once
// per frame. It does NOT include tui-item.h — the scene hands it a
// TuiCursorInfo rather than a focused item.
class TuiTerminal : public QObject {
    Q_OBJECT
public:
    // Takes ownership of the tty (the TuiScreenBase ctor builds the impl via
    // its 3-way isatty/QOREJS_TTY branch, then moves it in).
    TuiTerminal(std::unique_ptr<TuiAnsiTty> tty, TuiTerminalConfig cfg,
                QObject* parent = nullptr);
    ~TuiTerminal() override;

    // --- lifecycle (called from TuiScreenBase::initTerminal, after its guards) ---
    void start(bool altScreen);   // tty->setAltScreen + tty->start
    void stop();                  // tty->stop (idempotent)

    // Swap the tty post-construction. Used when a host supplies a device via the
    // Screen's ttyDevice property after the ctor's stand-in tty: destroys the
    // stand-in (Qt auto-disconnects its signals on destruction), reconnects the
    // new tty's dataReceived/sizeChanged/closed, and refreshes the cached tier.
    // No-op if null. Call before start() so start()/pushRestore hit the new tty.
    void replaceTty(std::unique_ptr<TuiAnsiTty> tty);

    // --- size surface ---
    // The size is what the other end says, over a socket anything at all. Every
    // cell takes memory, and all of them are painted and sent for a full frame.
    static constexpr int kMaxColumns = 1000;
    static constexpr int kMaxRows    = 500;
    QSize termSize() const;       // m_tty->size(), at most kMaxColumns x kMaxRows
    QSize size() const;           // the REGION: Fullscreen == termSize;
                                  //   InlineBottom == (termW, min(regionHeight, termH-1))
    int   originRow() const;      // 1 (Fullscreen) | termH - size().height() + 1 (Inline)
    bool  altScreen() const { return m_cfg.placement == TuiTerminalConfig::Fullscreen; }

    // --- placement (reactive; §5) ---
    // Flipping at runtime is how an InlineRegion hands the whole terminal to a
    // modal and takes it back: enter/leave the alt-screen, re-push the restore
    // sequence, force a full re-emit at the new originRow, and announce the
    // region change. The normal buffer (and the region's scrollback) is intact
    // on the way back, because the alt-screen never touched it.
    TuiTerminalConfig::Placement placement() const { return m_cfg.placement; }
    void setPlacement(TuiTerminalConfig::Placement p);

    // Capabilities derived from placement (§5): overlays need room above the
    // region, scrollback logging needs a normal buffer to scroll into.
    bool supportsOverlays() const { return altScreen(); }
    bool supportsLog() const { return !altScreen(); }

    // --- painting surface ---
    tui::CellBuffer& buffer() { return m_back; }   // back buffer; doRender sizes+clears+paints into it
    tui::ColorTier   colorTier() const { return m_tier; }

    // §7.1: tty size+caps established. Local/Headless/Buffer are always ready;
    // a StreamTty gates on the client handshake so the Screen defers the first
    // render until size/colorTier are known (no stale 80x24 frame).
    bool ready() const { return m_tty ? m_tty->ready() : true; }

    // --- frame output ---
    // Emits diff-vs-front (or full when forced), cursor sequence, writes to the
    // tty, swaps front=back, updates lastOutput. Forced when: first frame,
    // m_forceFull set, or the region changed size since last frame (detected as
    // a back/front dimension mismatch, since doRender sizes back to size()
    // before painting). Equivalent to the two old doRender emit blocks. Writes
    // nothing when neither a cell nor the cursor changed.
    void present(const TuiCursorInfo& cursor);

    // --- configuration (reactive) ---
    bool diffEnabled() const { return m_diffEnabled; }
    void setDiffEnabled(bool e);
    void setRegionHeight(int h);   // InlineBottom effective region (post-clamp)

    // SGR mouse tracking toggled (the Screen owns the MouseMode Q_PROPERTY and
    // emits the enable/disable bytes itself; this just records the state so the
    // restore-seq seam reflects it). Rebuilds + pushes the restore sequence.
    void noteMouseTracking(bool tracked);

    // Ctrl-C (0x03) handling. Default true: the terminal layer swallows it and
    // emits `interrupted` (the long-standing behaviour — a top-level app quits
    // on Ctrl-C). False: 0x03 is delivered as a normal keyEvent so a focused
    // widget (e.g. the Terminal emulator) can forward it to a device shell.
    // Forwarded via TuiScreenBase::interceptCtrlC for QML.
    bool interceptCtrlC() const { return m_interceptCtrlC; }
    void setInterceptCtrlC(bool v) { m_interceptCtrlC = v; }

    // --- inline scrollback (InlineBottom only) ---
    // Scrolls `text` (one or more lines) into the real scrollback above the region
    // (its own direct write — present() emits no user text), then redraws the
    // region in place by setting m_forceFull and calling present(). Escape
    // sequences in the text are passed on, so a message can have colors.
    void log(const QString& text);

    // --- test seams ---
    QByteArray lastOutput() const { return m_lastOutput; }

    // --- reverse-direction forwarders (BufferAnsiTty test double path) ---
    void sendInput(const QByteArray& b) { m_tty->sendInput(b); }
    void sendResize(int cols, int rows) { m_tty->sendResize(cols, rows); }
    QByteArray capturedOutput() const { return m_tty->capturedOutput(); }

    // Raw endpoint — for the few writes that bypass present() (mouse SGR,
    // inline exit-sequence, inline region allocation). All other output goes
    // through present().
    TuiAnsiTty* tty() const { return m_tty.get(); }

signals:
    void keyEvent(const tui::KeyEvent& ev);
    void mouseEvent(const tui::MouseEvent& ev);
    void interrupted();    // Ctrl-C (0x03) seen — Terminal stops the drain here
    void termResized(QSize newSize);   // tty sizeChanged relay -> Screen::onSigwinch
    void restarted();      // the peer lost what it was sent: tell it all modes again
    void closed();

private:
    void onTtyData(const QByteArray& bytes);   // feed KeyParser, (re)start escape timer, drain
    void onEscapeTimeout();                    // flushEscape + drain
    void onTtySizeChanged();                   // emit termResized (clamp is the Screen's job)
    void onTtyColorTierChanged();              // §7.1: refresh cached tier + force a full re-emit
    void onTtyRestarted();                     // force a full re-emit, relay
    void drainEvents();                        // KeyParser -> keyEvent / mouseEvent / interrupted
    void appendCursorSequence(QByteArray& out, const TuiCursorInfo& ci,
                              int startRow) const;
    // Build the teardown bytes (tui::restoreSequence) from placement + mouse
    // state and hand them to the tty via setRestoreSequence (§5.3). LocalTty
    // ignores them (its signal-safe doRestore is the authority); a non-local
    // tty (StreamTty) stores + sends them on stop(). Called on start() and on
    // every mouse-tracking toggle.
    void pushRestore();

    std::unique_ptr<TuiAnsiTty> m_tty;
    TuiTerminalConfig           m_cfg;
    tui::CellBuffer             m_back;
    tui::CellBuffer             m_front;
    tui::ColorTier              m_tier = tui::ColorTier::Ansi16;
    tui::KeyParser              m_keyParser;
    QTimer*                     m_escapeTimer = nullptr;
    QByteArray                  m_lastOutput;
    QByteArray                  m_cursorSent;   // where and how the terminal has its cursor
    bool                        m_everRendered = false;
    bool                        m_diffEnabled  = true;
    bool                        m_forceFull    = false;
    bool                        m_mouseTracked = false;   // for the restore-seq seam
    bool                        m_interceptCtrlC = true;  // see interceptCtrlC()
    int                         m_regionHeight = 0;   // InlineBottom effective region
};
