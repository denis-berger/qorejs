#include "tui_screen.h"

#include <sys/ioctl.h>
#include <unistd.h>

TuiScreen::TuiScreen(QObject* parent) : TuiScreenBase(parent) {}

void TuiScreen::componentComplete() {
    initTerminal(/*altScreen=*/true);
    if (!s_active) return;  // initTerminal failed

    doRender();
    grantInitialFocus();
}

void TuiScreen::doRender() {
    m_renderPending = false;

    struct winsize ws;
    int cols = 80;
    int rows = 24;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) {
        if (ws.ws_col > 0) cols = ws.ws_col;
        if (ws.ws_row > 0) rows = ws.ws_row;
    }

    bool firstRender = (m_columns == 0 && m_rows == 0);
    bool sizeChanged = !firstRender && (cols != m_columns || rows != m_rows);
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

    QByteArray out;
    if (m_diffEnabled && !sizeChanged)
        tui::emitDiff(m_frontBuffer, m_buffer, m_tier, out);
    else
        tui::emitFull(m_buffer, m_tier, out);
    appendCursorSequence(out, /*startRow=*/1);
    m_lastOutput = out;
    ::write(STDOUT_FILENO, out.constData(), out.size());
    m_frontBuffer = m_buffer;

    if (sizeChanged)
        emit resized();
}
