#include "tui-terminal.h"

#include "tui/terminal/restore-sequences.h"

#include <QtGlobal>
#include <QLatin1Char>
#include <QString>

// -----------------------------------------------------------------------------

TuiTerminal::TuiTerminal(std::unique_ptr<TuiAnsiTty> tty, TuiTerminalConfig cfg,
                         QObject* parent)
    : QObject(parent)
    , m_tty(std::move(tty))
    , m_cfg(cfg)
    , m_tier(m_tty ? m_tty->colorTier() : tui::ColorTier::Ansi16)
{
    // The escape timer fires when nothing followed an ESC for long enough to
    // rule out a multi-byte sequence, flushing a bare Escape. Never started
    // unless onTtyData runs, which requires start() -> the interactive path.
    m_escapeTimer = new QTimer(this);
    m_escapeTimer->setSingleShot(true);
    connect(m_escapeTimer, &QTimer::timeout, this, &TuiTerminal::onEscapeTimeout);

    if (m_tty) {
        connect(m_tty.get(), &TuiAnsiTty::dataReceived,    this, &TuiTerminal::onTtyData);
        connect(m_tty.get(), &TuiAnsiTty::sizeChanged,     this, &TuiTerminal::onTtySizeChanged);
        connect(m_tty.get(), &TuiAnsiTty::colorTierChanged,this, &TuiTerminal::onTtyColorTierChanged);
        connect(m_tty.get(), &TuiAnsiTty::restarted,       this, &TuiTerminal::onTtyRestarted);
        connect(m_tty.get(), &TuiAnsiTty::closed,          this, &TuiTerminal::closed);
    }
}

// -----------------------------------------------------------------------------

TuiTerminal::~TuiTerminal()
{
    if (m_tty)
        m_tty->stop();
}

// -----------------------------------------------------------------------------

void TuiTerminal::start(bool altScreen)
{
    if (!m_tty)
        return;
    m_tty->setAltScreen(altScreen);
    m_tty->start();
    // Placement is now known — hand the tty its teardown bytes (§5.3). LocalTty
    // ignores them (its signal-safe doRestore is authoritative); a non-local
    // tty stores + replays them on stop().
    pushRestore();
}

void TuiTerminal::stop()
{
    if (m_tty)
        m_tty->stop();
}

// -----------------------------------------------------------------------------

void TuiTerminal::replaceTty(std::unique_ptr<TuiAnsiTty> tty)
{
    if (!tty)
        return;
    // Reassigning m_tty destroys the stand-in; Qt auto-disconnects its signals
    // when the sender QObject is destroyed, so only the new tty needs wiring.
    m_tty = std::move(tty);
    if (m_tty) {
        m_tier = m_tty->colorTier();
        connect(m_tty.get(), &TuiAnsiTty::dataReceived,    this, &TuiTerminal::onTtyData);
        connect(m_tty.get(), &TuiAnsiTty::sizeChanged,     this, &TuiTerminal::onTtySizeChanged);
        connect(m_tty.get(), &TuiAnsiTty::colorTierChanged,this, &TuiTerminal::onTtyColorTierChanged);
        connect(m_tty.get(), &TuiAnsiTty::restarted,       this, &TuiTerminal::onTtyRestarted);
        connect(m_tty.get(), &TuiAnsiTty::closed,          this, &TuiTerminal::closed);
    }
}

// -----------------------------------------------------------------------------

QSize TuiTerminal::termSize() const
{
    return m_tty ? m_tty->size().boundedTo(QSize(kMaxColumns, kMaxRows)) : QSize(80, 24);
}

QSize TuiTerminal::size() const
{
    const QSize t = termSize();
    if (m_cfg.placement == TuiTerminalConfig::Fullscreen)
        return t;
    // InlineBottom: the region sits at the bottom of the normal buffer; never
    // taller than termRows-1 (leave at least the prompt's own line visible).
    const int h = (t.height() > 1) ? qMin(m_regionHeight, t.height() - 1)
                                   : m_regionHeight;
    return QSize(t.width(), h);
}

int TuiTerminal::originRow() const
{
    if (m_cfg.placement == TuiTerminalConfig::Fullscreen)
        return 1;
    return termSize().height() - size().height() + 1;
}

// -----------------------------------------------------------------------------

void TuiTerminal::setPlacement(TuiTerminalConfig::Placement p)
{
    if (m_cfg.placement == p)
        return;
    m_cfg.placement = p;

    // The tty must agree about alt-screen: LocalTty's async-signal-safe
    // atexit/signal doRestore reads its own flag, so a crash while flipped
    // would otherwise emit the wrong restore bytes.
    if (m_tty) {
        m_tty->setAltScreen(altScreen());
        m_tty->write(altScreen() ? QByteArray(tui::kEnterAlt)
                                 : QByteArray(tui::kRestoreAlt));
    }
    // Same reason, for a tty that replays the sequence itself on stop().
    pushRestore();

    // The next frame lands at a different originRow over different content;
    // a diff against the old front buffer would be nonsense.
    m_forceFull = true;

    // The region changed even though the terminal did not — the Screen re-runs
    // prepareRegion + re-sizes the back buffer off this.
    emit termResized(termSize());
}

void TuiTerminal::setDiffEnabled(bool e)
{
    m_diffEnabled = e;
}

void TuiTerminal::setRegionHeight(int h)
{
    m_regionHeight = h;
}

// -----------------------------------------------------------------------------

void TuiTerminal::noteMouseTracking(bool tracked)
{
    if (m_mouseTracked == tracked)
        return;
    m_mouseTracked = tracked;
    pushRestore();
}

// -----------------------------------------------------------------------------

void TuiTerminal::pushRestore()
{
    if (m_tty)
        m_tty->setRestoreSequence(tui::restoreSequence(altScreen(), m_mouseTracked));
}

// -----------------------------------------------------------------------------

void TuiTerminal::present(const TuiCursorInfo& cursor)
{
    const int startRow = originRow();
    // Unified stale-diff rule. Equivalent to both old doRender emit blocks:
    //   Fullscreen gate: m_diffEnabled && !sizeChanged && !firstRender
    //   Inline gate:     m_diffEnabled && !sizeChanged   (firstRender folded in)
    // firstFrame covers the first-render term; the back/front dimension
    // mismatch covers every cols/rows/clamp/buffer-resize change (doRender
    // sizes m_back to size() before painting, and m_front is last frame's back).
    const bool regionChanged = (m_back.cols() != m_front.cols() ||
                                m_back.rows() != m_front.rows());
    const bool force = !m_everRendered || m_forceFull || regionChanged;

    m_back.mendWide();

    QByteArray out;
    if (m_diffEnabled && !force) {
        tui::emitDiff(m_front, m_back, m_tier, out, startRow);
    } else {
        // Inline full path: emitFull writes exactly `cols` cells per row with
        // no erase, so a width shrink would leave the previous wider frame's
        // tail on screen. Clear from the region top to end of screen first
        // (ED, mode 0 — leaves the scrollback above intact). Fullscreen uses
        // the alt-screen so there is no tail to clear.
        if (!altScreen())
            out += "\x1b[" + QByteArray::number(startRow) + ";1H\x1b[J";
        tui::emitFull(m_back, m_tier, out, startRow);
    }

    // A render may change nothing one can see: an animation on a hidden page. Then
    // there is nothing to send, which over a network would wake up both ends.
    QByteArray cursorSequence;
    appendCursorSequence(cursorSequence, cursor, startRow);
    if (!out.isEmpty() || force || cursorSequence != m_cursorSent)
        out += cursorSequence;
    m_cursorSent = cursorSequence;

    m_lastOutput   = out;
    if (!out.isEmpty())
        m_tty->write(out);

    m_forceFull    = false;
    m_everRendered = true;
    m_front        = m_back;   // copy: sizes m_front, matches the old per-frame assignment
}

// -----------------------------------------------------------------------------

void TuiTerminal::appendCursorSequence(QByteArray& out, const TuiCursorInfo& ci,
                                       int startRow) const
{
    if (ci.visible) {
        // CUP (1-based) to the cursor cell, set DECSCUSR shape, show cursor.
        out += "\x1b[" + QByteArray::number(startRow + ci.row) + ';'
             + QByteArray::number(ci.col + 1) + 'H';
        out += "\x1b[" + QByteArray::number(ci.shape) + " q";
        out += "\x1b[?25h";
    } else {
        // No hardware cursor this frame — keep it hidden.
        out += "\x1b[?25l";
    }
}

// -----------------------------------------------------------------------------

void TuiTerminal::log(const QString& text)
{
    // InlineBottom only (sole caller: TuiInlineRegion::log). Scroll the text
    // into the real scrollback ABOVE the region, then force a full present() to
    // redraw the region in place at originRow(). §5.2: the same m_forceFull flag
    // covers first-frame / resize / log — the three stale-diff causes — so log
    // no longer needs its own emitFull+tail path (the pre-amble below is the
    // only part that writes user text; present() redraws from m_back).
    const int regionTop = originRow();

    QByteArray pre;
    // Cursor to region top, clear to end of screen.
    pre += "\x1b[" + QByteArray::number(regionTop) + ";1H\x1b[J";

    // Print the log text + newlines to scroll it into scrollback. The tty is in
    // raw mode (OPOST off) for key reading, so a bare LF keeps its column and
    // multi-line text staircases — emit CR+LF for embedded newlines. A newline
    // at the end ends the last line, it is not an empty one.
    QString scrolled = text;
    if (scrolled.endsWith(QLatin1Char('\n')))
        scrolled.chop(1);
    scrolled.replace(QLatin1Char('\n'), QStringLiteral("\r\n"));
    pre += scrolled.toUtf8();
    pre += "\x1b[0m";

    // One newline per row of the region: wherever the text ended, below the region
    // top or on the last row after scrolling, its last line is now right above it.
    pre += QByteArray(size().height(), '\n');

    m_tty->write(pre);          // disturbs the glass (scrolls the region up)

    // Redraw the region in place. A hidden cursor matches the original tail
    // ("\x1b[?25l"); the next real render re-asserts the focused item's cursor.
    m_forceFull = true;
    present(TuiCursorInfo{});
}

// -----------------------------------------------------------------------------

void TuiTerminal::onTtyData(const QByteArray& bytes)
{
    if (bytes.isEmpty())
        return;

    m_keyParser.feed(bytes.constData(), static_cast<size_t>(bytes.size()));

    // From the last ESC on, not from the first: the bytes of a key may come one by
    // one, and the timer of an earlier key must not cut this one in two.
    if (m_keyParser.escapePending())
        m_escapeTimer->start(50);
    else
        m_escapeTimer->stop();

    drainEvents();
}

// -----------------------------------------------------------------------------

void TuiTerminal::onEscapeTimeout()
{
    m_keyParser.flushEscape();
    drainEvents();
}

// -----------------------------------------------------------------------------

void TuiTerminal::onTtySizeChanged()
{
    // The Screen (onSigwinch) re-clamps its regionHeight and schedules a
    // re-render; present()'s region-change detection then forces a full frame.
    emit termResized(termSize());
}

void TuiTerminal::onTtyColorTierChanged()
{
    // §7.1: the StreamTty handshake (or a later recap) changed the caps. Refresh
    // the cached tier and force a full re-emit — a tier-only change leaves the
    // region size unchanged, so present()'s regionChanged would be false and a
    // diff would ship stale colors. Reuse termResized as the "schedule a render"
    // channel (the Screen's onSigwinch -> scheduleRender coalesces via
    // m_renderPending, so firing this and sizeChanged back-to-back is safe).
    m_tier = m_tty ? m_tty->colorTier() : m_tier;
    m_forceFull = true;
    emit termResized(termSize());
}

// -----------------------------------------------------------------------------

void TuiTerminal::onTtyRestarted()
{
    // The screen tells it about the mouse again, and renders (sizeChanged follows).
    m_forceFull = true;
    emit restarted();
}

// -----------------------------------------------------------------------------

void TuiTerminal::drainEvents()
{
    while (m_keyParser.hasEvent()) {
        const tui::InputEvent next = m_keyParser.nextEvent();
        if (const auto* mouse = std::get_if<tui::MouseEvent>(&next)) {
            emit mouseEvent(*mouse);
            continue;
        }
        const tui::KeyEvent& ev = std::get<tui::KeyEvent>(next);

        // Ctrl-C: let the host exit before it sees anything that came after. One
        // that stays (the REPL) gets the rest in the next turn.
        // A Screen that forwards interrupts (interceptCtrlC == false) — e.g. one
        // hosting a Terminal emulator wired to a device shell — instead gets the
        // 0x03 delivered as a normal keyEvent to forward itself.
        if (ev.key == tui::Key(0x03) && m_interceptCtrlC) {
            if (m_keyParser.hasEvent())
                QMetaObject::invokeMethod(this, &TuiTerminal::drainEvents, Qt::QueuedConnection);
            emit interrupted();
            return;
        }

        emit keyEvent(ev);
    }
}
