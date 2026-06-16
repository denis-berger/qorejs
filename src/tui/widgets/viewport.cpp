#include "viewport.h"

// -----------------------------------------------------------------------------

TuiViewport::TuiViewport(QObject* parent)
    : TuiItem(parent)
{
    // The viewport node (yogaNode()) must be sized purely by its flex parent
    // (grow/shrink/explicit size), NOT by its content — otherwise an
    // overflowing content inflates the viewport and inflates every ancestor,
    // so the viewport can never be smaller than the content and scrolling is
    // impossible.  Child items are parented under this private content root
    // (see yogaContentNode()) instead of the viewport node, and laid out in
    // a separate pass sized to the content area.  Default Yoga column +
    // align-items:stretch lets a single fillWidth child fill the content
    // width and stack to its natural height.
    m_contentRoot = YGNodeNew();
}

// -----------------------------------------------------------------------------

TuiViewport::~TuiViewport()
{
    if (m_contentRoot) {
        // Detach children first so their (still-alive) TuiItem destructors
        // don't try to remove themselves from a freed owner.
        YGNodeRemoveAllChildren(m_contentRoot);
        YGNodeFree(m_contentRoot);
        m_contentRoot = nullptr;
    }
}

// -----------------------------------------------------------------------------

// contentWidth/contentHeight are inherited from TuiItem; here their >0 value
// is the fixed content-area size, else fall back to the measured natural size.
int TuiViewport::effContentWidth() const
{
    return contentWidth() > 0 ? contentWidth() : m_measuredContentWidth;
}

// -----------------------------------------------------------------------------

int TuiViewport::effContentHeight() const
{
    return contentHeight() > 0 ? contentHeight() : m_measuredContentHeight;
}

// -----------------------------------------------------------------------------

int TuiViewport::scrollX() const
{
    return m_scrollX;
}

// -----------------------------------------------------------------------------

void TuiViewport::setScrollX(int v)
{
    if (m_scrollX == v)
        return;
    m_scrollX = v;
    // Defer clamping until after componentComplete — QML may set
    // contentWidth/Height after scrollX/Y, so the content extent isn't known
    // yet during construction.
    if (m_completed)
        clampScroll();
    emit scrollXChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiViewport::scrollY() const
{
    return m_scrollY;
}

// -----------------------------------------------------------------------------

void TuiViewport::setScrollY(int v)
{
    if (m_scrollY == v)
        return;
    m_scrollY = v;
    if (m_completed)
        clampScroll();
    emit scrollYChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

bool TuiViewport::clipsChildren() const
{
    return true;
}

// -----------------------------------------------------------------------------

void TuiViewport::componentComplete()
{
    TuiItem::componentComplete();
    m_completed = true;
    // Clamp now that all properties (contentWidth/Height, height, etc.) are
    // set.  During construction QML may set scrollX/Y before the content
    // extent is known, so the setter deferred clamping to here.
    clampScroll();
}

// -----------------------------------------------------------------------------

void TuiViewport::applyLayoutResults()
{
    int parentAbsX = 0, parentAbsY = 0;
    if (auto* pi = qobject_cast<TuiItem*>(parent())) {
        parentAbsX = pi->x();
        parentAbsY = pi->y();
    }
    m_x = parentAbsX + int(YGNodeLayoutGetLeft(m_ygNode));
    m_y = parentAbsY + int(YGNodeLayoutGetTop(m_ygNode));
    m_width = int(YGNodeLayoutGetWidth(m_ygNode));
    m_height = int(YGNodeLayoutGetHeight(m_ygNode));

    // Lay out the content subtree in its own pass, sized to the content area:
    // the declared contentWidth/Height when set, else the viewport width and
    // the content's natural (intrinsic) height.  This is independent of the
    // viewport size, so the content can overflow and be scrolled.
    int cw = contentWidth() > 0 ? contentWidth() : viewportWidth();
    YGNodeStyleSetWidth(m_contentRoot, float(cw));
    if (contentHeight() > 0)
        YGNodeStyleSetHeight(m_contentRoot, float(contentHeight()));
    else
        YGNodeStyleSetHeightAuto(m_contentRoot);
    YGNodeCalculateLayout(m_contentRoot, float(cw),
                          contentHeight() > 0 ? float(contentHeight()) : YGUndefined,
                          YGDirectionLTR);
    m_measuredContentWidth  = int(YGNodeLayoutGetWidth(m_contentRoot));
    m_measuredContentHeight = int(YGNodeLayoutGetHeight(m_contentRoot));

    // Children get content-relative coordinates (origin 0,0).
    int savedX = m_x, savedY = m_y;
    m_x = 0;
    m_y = 0;
    for (auto* child : m_children)
        child->applyLayoutResults();
    m_x = savedX;
    m_y = savedY;
}

// -----------------------------------------------------------------------------

void TuiViewport::paint(tui::CellBuffer& buf, tui::ColorTier tier)
{
    if (!isVisible() || width() <= 0 || height() <= 0)
        return;

    int ox = contentOriginX(), oy = contentOriginY();
    int vw = viewportWidth(), vh = viewportHeight();
    int cw = qMax(effContentWidth(), vw);
    int ch = qMax(effContentHeight(), vh);

    if (m_contentBuffer.cols() != cw || m_contentBuffer.rows() != ch)
        m_contentBuffer.resize(cw, ch);
    if (m_clearPerFrame)
        m_contentBuffer.clear();

    for (int i = 0; i < childCount(); ++i)
        paintSubTree(childAt(i), m_contentBuffer, tier);

    clampScroll();

    // Blit the scrolled content into the inner viewport.
    buf.blit(m_contentBuffer, m_scrollX, m_scrollY, x() + ox, y() + oy, vw, vh);
}

// -----------------------------------------------------------------------------

void TuiViewport::paintSubTree(TuiItem* item, tui::CellBuffer& buf,
                               tui::ColorTier tier)
{
    if (!item->isVisible())
        return;
    item->paint(buf, tier);
    if (!item->clipsChildren())
        for (int i = 0; i < item->childCount(); ++i)
            paintSubTree(item->childAt(i), buf, tier);
}

// -----------------------------------------------------------------------------

void TuiViewport::clampScroll()
{
    int cw = effContentWidth();
    int ch = effContentHeight();
    m_scrollX = qBound(0, m_scrollX, qMax(0, cw - viewportWidth()));
    m_scrollY = qBound(0, m_scrollY, qMax(0, ch - viewportHeight()));
}
