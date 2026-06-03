#include "scrollview.h"

#include "tui/render/unicode_width.h"
#include "tui/input/key.h"

TuiScrollView::TuiScrollView(QObject* parent) : TuiItem(parent) {}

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

    int cw = m_contentWidth > 0 ? m_contentWidth : width();
    int ch = m_contentHeight > 0 ? m_contentHeight : height();

    if (m_contentBuffer.cols() != cw || m_contentBuffer.rows() != ch)
        m_contentBuffer.resize(cw, ch);
    m_contentBuffer.clear();

    for (int i = 0; i < childCount(); ++i)
        paintSubTree(childAt(i), m_contentBuffer, tier);

    clampScroll();

    buf.blit(m_contentBuffer, m_scrollX, m_scrollY, x(), y(), width(), height());

    if (m_showScrollBar && ch > height() && width() > 0) {
        int barCol = x() + width() - 1;
        int barRow = y() + (m_scrollY * height()) / ch;
        barRow = qBound(y(), barRow, y() + height() - 1);
        buf.setCell(barCol, barRow, {U'▐', tui::ColorDefault, tui::ColorDefault, tui::AttrDim});
    }
}

bool TuiScrollView::keyEvent(int key, const QString& text) {
    int ch = m_contentHeight > 0 ? m_contentHeight : height();
    switch (key) {
    case tui::Up:
        setScrollY(m_scrollY - 1);
        return true;
    case tui::Down:
        setScrollY(m_scrollY + 1);
        return true;
    case tui::PageUp:
        setScrollY(m_scrollY - qMax(1, height()));
        return true;
    case tui::PageDown:
        setScrollY(m_scrollY + qMax(1, height()));
        return true;
    case tui::Home:
        setScrollY(0);
        return true;
    case tui::End:
        setScrollY(ch - height());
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
    int cw = m_contentWidth > 0 ? m_contentWidth : width();
    int ch = m_contentHeight > 0 ? m_contentHeight : height();
    m_scrollX = qBound(0, m_scrollX, qMax(0, cw - width()));
    m_scrollY = qBound(0, m_scrollY, qMax(0, ch - height()));
}
