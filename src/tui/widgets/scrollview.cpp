#include "scrollview.h"

#include "tui/render/unicode_width.h"
#include "tui/input/key.h"
#include "tui/tui_glyphs.h"

TuiScrollView::TuiScrollView(QObject* parent) : TuiItem(parent) {
    // The viewport node (yogaNode()) must be sized purely by its flex parent
    // (grow/shrink/explicit size), NOT by its content — otherwise an
    // overflowing content inflates the viewport and inflates every ancestor,
    // so the viewport can never be smaller than the content and scrolling is
    // impossible. To achieve that, child items are parented under this private
    // content root (see yogaContentNode()) instead of the viewport node, and
    // laid out in a separate pass sized to the content area. Default Yoga
    // column + align-items:stretch lets a single fillWidth child fill the
    // content width and stack to its natural height.
    m_contentRoot = YGNodeNew();
}

TuiScrollView::~TuiScrollView() {
    if (m_contentRoot) {
        // Detach children first so their (still-alive) TuiItem destructors
        // don't try to remove themselves from a freed owner.
        YGNodeRemoveAllChildren(m_contentRoot);
        YGNodeFree(m_contentRoot);
        m_contentRoot = nullptr;
    }
}

int TuiScrollView::effContentWidth() const {
    return m_contentWidth > 0 ? m_contentWidth : m_measuredContentWidth;
}
int TuiScrollView::effContentHeight() const {
    return m_contentHeight > 0 ? m_contentHeight : m_measuredContentHeight;
}

int TuiScrollView::contentWidth() const { return m_contentWidth; }
void TuiScrollView::setContentWidth(int v) {
    if (v < 0) v = 0;
    if (m_contentWidth == v) return;
    m_contentWidth = v;
    emit contentWidthChanged();
    scheduleRender();
}

int TuiScrollView::contentHeight() const { return m_contentHeight; }
void TuiScrollView::setContentHeight(int v) {
    if (v < 0) v = 0;
    if (m_contentHeight == v) return;
    m_contentHeight = v;
    emit contentHeightChanged();
    scheduleRender();
}

int TuiScrollView::scrollX() const { return m_scrollX; }
void TuiScrollView::setScrollX(int v) {
    if (m_scrollX == v) return;
    m_scrollX = v;
    clampScroll();
    emit scrollXChanged();
    scheduleRender();
}

int TuiScrollView::scrollY() const { return m_scrollY; }
void TuiScrollView::setScrollY(int v) {
    if (m_scrollY == v) return;
    m_scrollY = v;
    clampScroll();
    emit scrollYChanged();
    scheduleRender();
}

bool TuiScrollView::showScrollBar() const { return m_showScrollBar; }
void TuiScrollView::setShowScrollBar(bool v) {
    if (m_showScrollBar == v) return;
    m_showScrollBar = v;
    emit showScrollBarChanged();
    scheduleRender();
}

bool TuiScrollView::clipsChildren() const { return true; }

void TuiScrollView::applyAttachedProps() {
    TuiItem::applyAttachedProps();
    // A scroll container is a viewport: with no size or flex hint at all it
    // should fill its parent (like ScrollView in a real toolkit), not collapse
    // to 0 — its content is laid out separately and never sizes the viewport.
    // Only kick in when the user supplied nothing: no explicit/preferred size
    // (dimension still auto), no flexGrow, no cross-axis fill (alignSelf auto).
    YGNodeRef n = yogaNode();
    auto isAuto = [](YGValue v) {
        return v.unit == YGUnitAuto || v.unit == YGUnitUndefined;
    };
    if (isAuto(YGNodeStyleGetWidth(n)) && isAuto(YGNodeStyleGetHeight(n)) &&
        YGNodeStyleGetFlexGrow(n) == 0.0f &&
        YGNodeStyleGetAlignSelf(n) == YGAlignAuto) {
        YGNodeStyleSetFlexGrow(n, 1.0f);       // fill parent's main axis
        YGNodeStyleSetAlignSelf(n, YGAlignStretch);  // fill its cross axis
    }
}

void TuiScrollView::applyLayoutResults() {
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
    // the content's natural (intrinsic) height. This is independent of the
    // viewport size, so the content can overflow and be scrolled.
    int cw = m_contentWidth > 0 ? m_contentWidth : viewportWidth();
    YGNodeStyleSetWidth(m_contentRoot, float(cw));
    if (m_contentHeight > 0)
        YGNodeStyleSetHeight(m_contentRoot, float(m_contentHeight));
    else
        YGNodeStyleSetHeightAuto(m_contentRoot);
    YGNodeCalculateLayout(m_contentRoot, float(cw),
                          m_contentHeight > 0 ? float(m_contentHeight) : YGUndefined,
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

void TuiScrollView::paint(tui::CellBuffer& buf, tui::ColorTier tier) {
    if (!isVisible() || width() <= 0 || height() <= 0) return;

    int inset = borderInset();
    int vw = viewportWidth(), vh = viewportHeight();
    int cw = qMax(effContentWidth(), vw);
    int ch = qMax(effContentHeight(), vh);

    if (m_contentBuffer.cols() != cw || m_contentBuffer.rows() != ch)
        m_contentBuffer.resize(cw, ch);
    m_contentBuffer.clear();

    for (int i = 0; i < childCount(); ++i)
        paintSubTree(childAt(i), m_contentBuffer, tier);

    clampScroll();

    // Blit the scrolled content into the inner viewport, inside the border ring.
    buf.blit(m_contentBuffer, m_scrollX, m_scrollY, x() + inset, y() + inset, vw, vh);

    if (m_showScrollBar && ch > vh && vw > 0) {
        // The scrollbar thumb lives on the screen buffer at the item's rect, so
        // it draws through the painter (unlike the content, which renders into
        // the private content buffer above and is blitted in).  Item-local cols.
        int barCol = inset + vw - 1;
        int barRow = inset + (m_scrollY * vh) / ch;
        barRow = qBound(inset, barRow, inset + vh - 1);
        // Scrollbar thumb reads the Muted role (fg/bg/attrs), falling back to
        // the historical dim default.
        tui::Style mu = mutedStyle(themed(tui::Role::Base));
        uint32_t thumb = tui::scrollbarThumb(glyphPreset(tui::Glyph::Scrollbar),
                                             unicodeGlyphs());
        beginPaint(buf)->cell(barCol, barRow, int(thumb), mu.fg, mu.bg, uint8_t(mu.attrs));
    }
}

bool TuiScrollView::keyEvent(int key, const QString& text) {
    int ch = effContentHeight();
    switch (key) {
    case tui::Up:
        setScrollY(m_scrollY - 1);
        return true;
    case tui::Down:
        setScrollY(m_scrollY + 1);
        return true;
    case tui::PageUp:
        setScrollY(m_scrollY - qMax(1, viewportHeight()));
        return true;
    case tui::PageDown:
        setScrollY(m_scrollY + qMax(1, viewportHeight()));
        return true;
    case tui::Home:
        setScrollY(0);
        return true;
    case tui::End:
        setScrollY(ch - viewportHeight());
        return true;
    default:
        break;
    }
    return TuiItem::keyEvent(key, text);
}

void TuiScrollView::wheelEvent(TuiMouseEvent* ev) {
    if (ev->wheelDelta() > 0)
        setScrollY(m_scrollY - 3);
    else if (ev->wheelDelta() < 0)
        setScrollY(m_scrollY + 3);
    ev->setAccepted(true);
}

void TuiScrollView::paintSubTree(TuiItem* item, tui::CellBuffer& buf,
                                  tui::ColorTier tier) {
    if (!item->isVisible()) return;
    item->paint(buf, tier);
    if (!item->clipsChildren())
        for (int i = 0; i < item->childCount(); ++i)
            paintSubTree(item->childAt(i), buf, tier);
}

void TuiScrollView::clampScroll() {
    int cw = effContentWidth();
    int ch = effContentHeight();
    m_scrollX = qBound(0, m_scrollX, qMax(0, cw - viewportWidth()));
    m_scrollY = qBound(0, m_scrollY, qMax(0, ch - viewportHeight()));
}
