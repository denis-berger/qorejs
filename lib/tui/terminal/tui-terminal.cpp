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
    // Nothing came after an ESC: so it was the key.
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
    // The old one is destroyed, and its connections with it.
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
    // One row stays free for the prompt.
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

    // The signal handler of a local terminal restores by what it knows: it has to know this.
    if (m_tty) {
        m_tty->setAltScreen(altScreen());
        m_tty->write(altScreen() ? QByteArray(tui::kEnterAlt)
                                 : QByteArray(tui::kRestoreAlt));
    }
    pushRestore();

    // Other content at another place: there is nothing to compare with.
    m_forceFull = true;

    // The region has changed, though not the terminal. The screen comes back with the new size.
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
    // The buffer has the size of this frame, m_front that of the last one.
    const bool regionChanged = (m_back.cols() != m_front.cols() ||
                                m_back.rows() != m_front.rows());
    const bool force = !m_everRendered || m_forceFull || regionChanged;

    m_back.mendWide();

    QByteArray out;
    if (m_diffEnabled && !force) {
        tui::emitDiff(m_front, m_back, m_tier, out, startRow);
    } else {
        // Rows are not erased when they are written, so a wider frame before would leave its end. ED 0
        // leaves the scrollback alone.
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
        // Place (1-based), shape, show.
        out += "\x1b[" + QByteArray::number(startRow + ci.row) + ';'
             + QByteArray::number(ci.col + 1) + 'H';
        out += "\x1b[" + QByteArray::number(ci.shape) + " q";
        out += "\x1b[?25h";
    } else {
        out += "\x1b[?25l";
    }
}

// -----------------------------------------------------------------------------

void TuiTerminal::log(const QString& text)
{
    // The text goes above the region, and that is drawn anew by present().
    const int regionTop = originRow();

    QByteArray pre;
    // From the top of the region on all is cleared.
    pre += "\x1b[" + QByteArray::number(regionTop) + ";1H\x1b[J";

    // In raw mode LF does not go back to the first column. A newline at the end ends the last line,
    // it is not an empty one.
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

    // Without the cursor: the next frame shows it again.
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
    // The screen fits its region and draws.
    emit termResized(termSize());
}

void TuiTerminal::onTtyColorTierChanged()
{
    // The size is the same, so present() has to be told that all cells change. termResized() brings the
    // screen to draw.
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

        // The host may end before it sees what came after. One that stays (the REPL) gets the rest
        // in the next turn.
        if (ev.key == tui::Key(0x03) && m_interceptCtrlC) {
            if (m_keyParser.hasEvent())
                QMetaObject::invokeMethod(this, &TuiTerminal::drainEvents, Qt::QueuedConnection);
            emit interrupted();
            return;
        }

        emit keyEvent(ev);
    }
}
