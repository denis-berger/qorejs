#include "tui-screen.h"

#include <sys/ioctl.h>
#include <unistd.h>

// -----------------------------------------------------------------------------

TuiScreen::TuiScreen(QObject* parent)
    : TuiScreenBase(parent) {}

// -----------------------------------------------------------------------------

void TuiScreen::componentComplete()
{
    initTerminal(/*altScreen=*/true);
    if (!s_active)
        return;  // initTerminal failed

    doRender();
    grantInitialFocus();
}

// -----------------------------------------------------------------------------

void TuiScreen::doRender()
{
    m_renderPending = false;

    struct winsize ws;
    int cols = 80;
    int rows = 24;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) {
        if (ws.ws_col > 0)
            cols = ws.ws_col;
        if (ws.ws_row > 0)
            rows = ws.ws_row;
    }

    bool firstRender = !m_everRendered;
    m_everRendered = true;
    bool colsDiff = (cols != m_columns);
    bool rowsDiff = (rows != m_rows);
    bool sizeChanged = colsDiff || rowsDiff;
    m_columns = cols;
    m_rows = rows;

    if (m_buffer.cols() != cols || m_buffer.rows() != rows)
        m_buffer.resize(cols, rows);

    YGNodeStyleSetWidth(yogaNode(), float(cols));
    YGNodeStyleSetHeight(yogaNode(), float(rows));

    for (int i = 0; i < childCount(); ++i)
        applyAttachedPropsTree(childAt(i));

    YGNodeCalculateLayout(yogaNode(), float(cols), float(rows), YGDirectionLTR);
    applyLayoutResults();

    m_buffer.clear();

    for (int i = 0; i < childCount(); ++i)
        paintTree(childAt(i));
    paintOverlays();

    QByteArray out;
    if (m_diffEnabled && !sizeChanged && !firstRender)
        tui::emitDiff(m_frontBuffer, m_buffer, m_tier, out);
    else
        tui::emitFull(m_buffer, m_tier, out);
    appendCursorSequence(out, /*startRow=*/1);
    m_lastOutput = out;
    ::write(STDOUT_FILENO, out.constData(), out.size());
    m_frontBuffer = m_buffer;

    // On the first frame, m_columns/m_rows were pre-seeded by initTerminal(),
    // so colsChanged/rowsChanged are false here — but the columns/rows bindings
    // were evaluated at their initial 0 and need a notify to pick up the real
    // size.  resized() is reserved for genuine post-launch size changes.
    if (firstRender || colsDiff)
        emit columnsChanged();
    if (firstRender || rowsDiff)
        emit rowsChanged();
    if (sizeChanged && !firstRender)
        emit resized();
}
