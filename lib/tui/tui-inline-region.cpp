#include "tui-inline-region.h"

#include <QCoreApplication>

#include <sys/ioctl.h>
#include <unistd.h>

// -----------------------------------------------------------------------------

TuiInlineRegion::TuiInlineRegion(QObject* parent)
    : TuiScreenBase(parent) {}

// -----------------------------------------------------------------------------

TuiInlineRegion::~TuiInlineRegion()
{
    emitExitSequence();
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::emitExitSequence()
{
    if (m_exited || s_active != this)
        return;
    m_exited = true;

    struct winsize ws;
    int termRows = 24;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0)
        termRows = ws.ws_row;

    QByteArray seq;
    if (m_clearOnExit) {
        // Erase the region, leave cursor at region top.
        int regionTop = termRows - m_regionHeight + 1;
        seq += "\x1b[";
        seq += QByteArray::number(regionTop);
        seq += ";1H\x1b[J";
    } else {
        // Move cursor below the region so the shell prompt doesn't overwrite it.
        seq += "\x1b[";
        seq += QByteArray::number(termRows);
        seq += ";1H\n";
    }
    ::write(STDOUT_FILENO, seq.constData(), seq.size());
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::setRegionHeight(int v)
{
    if (m_regionHeight == v)
        return;
    m_regionHeight = v;
    emit regionHeightChanged();
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::setClearOnExit(bool v)
{
    if (m_clearOnExit == v)
        return;
    m_clearOnExit = v;
    emit clearOnExitChanged();
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::componentComplete()
{
    initTerminal(/*altScreen=*/false);
    if (!s_active)
        return;

    // The engine (and this object) is normally leaked at process exit, so the
    // destructor's restore never runs — finalize the region on app shutdown
    // instead, which covers exit()/Qt.quit() and the raw-mode Ctrl-C path
    // (QCoreApplication::exit(0) from TuiScreenBase::onStdinReady).
    if (auto* app = QCoreApplication::instance())
        connect(app, &QCoreApplication::aboutToQuit,
                this, [this] { emitExitSequence(); });

    if (m_regionHeight <= 0) {
        qWarning("Tui.InlineRegion: regionHeight must be > 0");
        return;
    }

    if (m_rows > 0 && m_regionHeight >= m_rows) {
        m_regionHeight = m_rows - 1;
        qWarning("Tui.InlineRegion: regionHeight clamped to %d (terminal has %d rows)",
                 m_regionHeight, m_rows);
    }

    // Allocate region: emit regionHeight newlines to push existing content up.
    QByteArray alloc;
    for (int i = 0; i < m_regionHeight; ++i)
        alloc += '\n';
    ::write(STDOUT_FILENO, alloc.constData(), alloc.size());

    m_buffer.resize(m_columns, m_regionHeight);
    m_frontBuffer.resize(m_columns, m_regionHeight);

    s_previousHandler = qInstallMessageHandler(tuiMessageHandler);

    doRender();
    grantInitialFocus();
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::doRender()
{
    m_renderPending = false;

    struct winsize ws;
    int cols = 80;
    int termRows = 24;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) {
        if (ws.ws_col > 0)
            cols = ws.ws_col;
        if (ws.ws_row > 0)
            termRows = ws.ws_row;
    }

    bool firstRender = !m_everRendered;
    m_everRendered = true;
    bool colsDiff = (cols != m_columns);
    bool rowsDiff = (termRows != m_rows);
    bool sizeChanged = colsDiff || firstRender;
    m_columns = cols;
    m_rows = termRows;

    if (termRows > 0 && m_regionHeight >= termRows) {
        m_regionHeight = termRows - 1;
        if (!m_shrinkWarned) {
            m_shrinkWarned = true;
            qWarning("Tui.InlineRegion: regionHeight shrunk to %d", m_regionHeight);
        }
        sizeChanged = true;
    }

    if (m_buffer.cols() != cols || m_buffer.rows() != m_regionHeight) {
        m_buffer.resize(cols, m_regionHeight);
        sizeChanged = true;
    }

    YGNodeStyleSetWidth(yogaNode(), float(cols));
    YGNodeStyleSetHeight(yogaNode(), float(m_regionHeight));

    for (int i = 0; i < childCount(); ++i)
        applyAttachedPropsTree(childAt(i));

    YGNodeCalculateLayout(yogaNode(), float(cols), float(m_regionHeight), YGDirectionLTR);
    applyLayoutResults();

    m_buffer.clear();

    for (int i = 0; i < childCount(); ++i)
        paintTree(childAt(i));

    int startRow = termRows - m_regionHeight + 1;

    QByteArray out;
    if (m_diffEnabled && !sizeChanged) {
        tui::emitDiff(m_frontBuffer, m_buffer, m_tier, out, startRow);
    } else {
        // Full redraw (first frame or a size change). emitFull writes exactly
        // `cols` cells per row with no erase, so a width shrink would leave the
        // previous, wider frame's tail on screen. Clear from the region top to
        // end of screen first (ED, mode 0 — leaves the scrollback above intact).
        out += "\x1b[";
        out += QByteArray::number(startRow);
        out += ";1H\x1b[J";
        tui::emitFull(m_buffer, m_tier, out, startRow);
    }
    appendCursorSequence(out, startRow);
    m_lastOutput = out;
    ::write(STDOUT_FILENO, out.constData(), out.size());
    m_frontBuffer = m_buffer;

    // See TuiScreen::doRender: notify the columns/rows bindings on the first
    // frame (size pre-seeded by initTerminal) and on genuine changes; reserve
    // resized() for genuine post-launch size changes.
    if (firstRender || colsDiff)
        emit columnsChanged();
    if (firstRender || rowsDiff)
        emit rowsChanged();
    if (sizeChanged && !firstRender)
        emit resized();
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::log(const QString& text)
{
    struct winsize ws;
    int termRows = m_rows;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) {
        if (ws.ws_row > 0)
            termRows = ws.ws_row;
    }

    int regionTop = termRows - m_regionHeight + 1;
    int lineCount = text.count(QLatin1Char('\n')) + 1;
    int extraNewlines = m_regionHeight - lineCount;
    if (extraNewlines < 0)
        extraNewlines = 0;

    QByteArray out;

    // Cursor to region top, clear to end of screen.
    out += "\x1b[";
    out += QByteArray::number(regionTop);
    out += ";1H\x1b[J";

    // Print the log text + newlines to scroll it into scrollback. The tty is in
    // raw mode (OPOST off) for key reading, so a bare LF keeps its column and
    // multi-line text staircases — emit CR+LF for embedded newlines. (Harmless
    // if ONLCR happens to be on: the terminal just sees a redundant CR.)
    QString scrolled = text;
    scrolled.replace(QLatin1Char('\n'), QStringLiteral("\r\n"));
    out += scrolled.toUtf8();
    out += '\n';
    for (int i = 0; i < extraNewlines; ++i)
        out += '\n';

    // Redraw the region at the bottom (same absolute position).
    int startRow = termRows - m_regionHeight + 1;
    tui::emitFull(m_buffer, m_tier, out, startRow);
    out += "\x1b[0m";
    out += "\x1b[?25l";  // keep cursor hidden until the next render

    ::write(STDOUT_FILENO, out.constData(), out.size());

    emit logged(text);
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::onSigwinch()
{
    char buf[16];
    ::read(s_sigwinchPipe[0], buf, sizeof(buf));

    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) {
        if (ws.ws_col > 0)
            m_columns = ws.ws_col;
        if (ws.ws_row > 0) {
            m_rows = ws.ws_row;
            if (m_regionHeight >= m_rows) {
                m_regionHeight = m_rows - 1;
                if (!m_shrinkWarned) {
                    m_shrinkWarned = true;
                    qWarning("Tui.InlineRegion: regionHeight shrunk to %d", m_regionHeight);
                }
            }
        }
    }
    scheduleRender();
}
