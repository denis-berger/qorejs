#include "tui-screen.h"

// -----------------------------------------------------------------------------

TuiScreen::TuiScreen(QObject* parent)
    : TuiScreenBase(TuiTerminalConfig::Fullscreen, parent) {}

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

    const QSize term = m_terminal->termSize();
    const int cols = term.width();
    const int rows = term.height();

    bool firstRender = !m_everRendered;
    m_everRendered = true;
    bool colsDiff = (cols != m_columns);
    bool rowsDiff = (rows != m_rows);
    bool sizeChanged = colsDiff || rowsDiff;
    m_columns = cols;
    m_rows = rows;

    // The terminal's region == full terminal for Fullscreen. Size the back
    // buffer to it before painting (present() detects the region change as a
    // back/front dimension mismatch and forces a full frame).
    const QSize region = m_terminal->size();
    tui::CellBuffer& buf = m_terminal->buffer();
    if (buf.cols() != region.width() || buf.rows() != region.height())
        buf.resize(region.width(), region.height());

    YGNodeStyleSetWidth(yogaNode(), float(region.width()));
    YGNodeStyleSetHeight(yogaNode(), float(region.height()));

    for (int i = 0; i < childCount(); ++i)
        applyAttachedPropsTree(childAt(i));

    YGNodeCalculateLayout(yogaNode(), float(region.width()), float(region.height()), YGDirectionLTR);
    applyLayoutResults();

    buf.clear();

    const tui::ColorTier tier = m_terminal->colorTier();
    for (int i = 0; i < childCount(); ++i)
        paintTree(childAt(i), buf, tier);
    paintOverlays(buf, tier);

    m_terminal->present(cursorInfoForFocused());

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
