#include "viewport.h"

#include "tui/tui-screen-base.h"

#include <QPointer>

#include <utility>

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
    return m_scrollX.now;
}

// -----------------------------------------------------------------------------

bool TuiViewport::scrollTo(Scroll& s, int to, int max)
{
    to = qMax(0, to);
    s.now = qMin(to, max);
    s.wanted = to > max ? to : -1;
    return std::exchange(s.seen, s.now) != s.now;
}

// -----------------------------------------------------------------------------

void TuiViewport::setScrollX(int v)
{
    if (scrollTo(m_scrollX, v, maxScrollX()))
        emit scrollXChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiViewport::scrollY() const
{
    return m_scrollY.now;
}

// -----------------------------------------------------------------------------

void TuiViewport::setScrollY(int v)
{
    const bool moved = scrollTo(m_scrollY, v, maxScrollY());
    const bool atEnd = std::exchange(m_atYEndSeen, atYEnd()) != atYEnd();
    scheduleRender();
    const QPointer<TuiViewport> guard(this);
    if (moved)
        emit scrollYChanged();
    if (guard && atEnd)
        emit atYEndChanged();
}

// -----------------------------------------------------------------------------

enum { ScrollXBit = 16, ScrollYBit = 32, AtYEndBit = 64 };

int TuiViewport::takeGeometryChanges()
{
    int changes = TuiItem::takeGeometryChanges();
    const auto fit = [](Scroll& s, int max) {
        s.now = qBound(0, s.wanted >= 0 ? s.wanted : s.now, max);
        return std::exchange(s.seen, s.now) != s.now;
    };
    if (fit(m_scrollX, maxScrollX()))
        changes |= ScrollXBit;
    if (fit(m_scrollY, maxScrollY()))
        changes |= ScrollYBit;
    if (std::exchange(m_atYEndSeen, atYEnd()) != atYEnd())
        changes |= AtYEndBit;
    return changes;
}

// -----------------------------------------------------------------------------

void TuiViewport::emitGeometryChanges(int changes)
{
    const QPointer<TuiViewport> guard(this);
    TuiItem::emitGeometryChanges(changes);
    if (guard && (changes & ScrollXBit))
        emit scrollXChanged();
    if (guard && (changes & ScrollYBit))
        emit scrollYChanged();
    if (guard && (changes & AtYEndBit))
        emit atYEndChanged();
}

// -----------------------------------------------------------------------------

// Where to scroll to, from `now`, to see from..from + length in `view` cells. What is
// larger than the view stays if some of it is seen already.
static int revealed(int now, int from, int length, int view)
{
    if (length >= view)
        return from < now + view && from + length > now ? now : from;
    return qBound(from + length - view, now, from);
}

void TuiViewport::reveal(const QRect& area)
{
    const int toX = revealed(m_scrollX.now, area.x(), area.width(), viewportWidth());
    const int toY = revealed(m_scrollY.now, area.y(), area.height(), viewportHeight());
    const QPointer<TuiViewport> guard(this);
    if (toX != m_scrollX.now)
        setScrollX(toX);
    if (guard && toY != m_scrollY.now)
        setScrollY(toY);
}

// -----------------------------------------------------------------------------

bool TuiViewport::clipsChildren() const
{
    return true;
}

// -----------------------------------------------------------------------------

void TuiViewport::applyLayoutResults()
{
    if (!isVisible())
        return;
    takeLayoutRect();

    layoutContent();
    // A scroll bar takes a column of the content, which may make that taller: whether there
    // has to be one is decided without it. Not in every frame, because with two widths in
    // turn Yoga lays out everything again each time.
    const QSize view = contentRect().size();
    if (m_barColumns ? view != m_barView || effContentHeight() < m_barHeight
                     : barColumns(effContentHeight()) > 0) {
        if (std::exchange(m_barColumns, 0))
            layoutContent();
        m_barColumns = barColumns(effContentHeight());
        if (m_barColumns)
            layoutContent();
        m_barView = view;
    }
    m_barHeight = effContentHeight();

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

void TuiViewport::layoutContent()
{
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
}

// -----------------------------------------------------------------------------

void TuiViewport::paint(tui::CellBuffer& buf, tui::ColorTier tier)
{
    if (!isVisible() || width() <= 0 || height() <= 0)
        return;

    const QRect view = contentRect().adjusted(0, 0, -m_barColumns, 0);
    m_scrollX.wanted = m_scrollY.wanted = -1;
    if (view.isEmpty())
        return;
    // Only what is seen is drawn: the content may be of any size.
    const int left = m_scrollX.now, top = m_scrollY.now;
    if (m_window.cols() != view.width() || m_window.rows() != view.height())
        m_window.resize(view.width(), view.height());
    m_window.setOrigin(left, top);
    m_window.clear();
    paintBackground(m_window);
    for (int i = 0; i < childCount(); ++i)
        if (!childAt(i)->isOverlay())
            TuiScreenBase::paintTree(childAt(i), m_window, tier);

    buf.blit(m_window, left, top, view.x(), view.y(), view.width(), view.height());
}
