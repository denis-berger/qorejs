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

// The cursor for one frame, as present() needs it. {visible=false} hides it.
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

// Between the screen and its terminal (TuiAnsiTty). The screen paints into buffer() and calls
// present(), which sends what has changed. The bytes that come in become keys and mouse events. It
// knows nothing of items. Design: plans/011-tui-terminal-abstraction.md.
class TuiTerminal : public QObject {
    Q_OBJECT
public:
    // Owns the terminal.
    TuiTerminal(std::unique_ptr<TuiAnsiTty> tty, TuiTerminalConfig cfg,
                QObject* parent = nullptr);
    ~TuiTerminal() override;

    // --- lifecycle (called from TuiScreenBase::initTerminal, after its guards) ---
    void start(bool altScreen);   // tty->setAltScreen + tty->start
    void stop();                  // tty->stop (idempotent)

    // Another terminal instead, for a ttyDevice. Before start(). Nothing happens for null.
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

    // --- placement (can change) ---
    // While a modal has the whole terminal, an InlineRegion is Fullscreen. The alternate screen
    // leaves the other one as it is, so everything is there again after that.
    TuiTerminalConfig::Placement placement() const { return m_cfg.placement; }
    void setPlacement(TuiTerminalConfig::Placement p);

    // A Popup needs room above the region, log() needs a scrollback.
    bool supportsOverlays() const { return altScreen(); }
    bool supportsLog() const { return !altScreen(); }

    // --- painting surface ---
    tui::CellBuffer& buffer() { return m_back; }   // back buffer; doRender sizes+clears+paints into it
    tui::ColorTier   colorTier() const { return m_tier; }

    // Size and colors are known: see TuiAnsiTty::ready().
    bool ready() const { return m_tty ? m_tty->ready() : true; }

    // --- frame output ---
    // Sends the cells that differ from the last frame, and the cursor. All cells in the first
    // frame, when the region has another size, and when m_forceFull is set. Nothing at all if
    // neither a cell nor the cursor has changed.
    void present(const TuiCursorInfo& cursor);

    // --- configuration (reactive) ---
    bool diffEnabled() const { return m_diffEnabled; }
    void setDiffEnabled(bool e);
    void setRegionHeight(int h);   // InlineBottom effective region (post-clamp)

    // Whether the terminal reports the mouse. The screen tells it to; this is for the restore sequence.
    void noteMouseTracking(bool tracked);

    // True (default): Ctrl+C emits `interrupted`. False: it is a key like others.
    bool interceptCtrlC() const { return m_interceptCtrlC; }
    void setInterceptCtrlC(bool v) { m_interceptCtrlC = v; }

    // --- inline scrollback (InlineBottom only) ---
    // Only for InlineBottom: scrolls `text`, one or more lines, into the scrollback above the
    // region and draws the region anew. Escape sequences in it are passed on, so a message can have
    // colors.
    void log(const QString& text);

    // --- test seams ---
    QByteArray lastOutput() const { return m_lastOutput; }

    // --- reverse-direction forwarders (BufferAnsiTty test double path) ---
    void sendInput(const QByteArray& b) { m_tty->sendInput(b); }
    void sendResize(int cols, int rows) { m_tty->sendResize(cols, rows); }
    QByteArray capturedOutput() const { return m_tty->capturedOutput(); }

    // For the little that does not go through present(): mouse mode, claiming and leaving a region.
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
    // Tells the terminal how to restore itself (TuiAnsiTty::setRestoreSequence()), after every change.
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
