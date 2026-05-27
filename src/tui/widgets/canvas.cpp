#include "canvas.h"

#include "tui/render/unicode_width.h"

TuiCanvas::TuiCanvas(QObject* parent) : TuiItem(parent) {}

int TuiCanvas::fg() const { return m_fg; }
void TuiCanvas::setFg(int v) {
    if (m_fg == v) return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

int TuiCanvas::bg() const { return m_bg; }
void TuiCanvas::setBg(int v) {
    if (m_bg == v) return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

void TuiCanvas::clear() {
    m_contentBuffer.clear();
    scheduleRender();
}

void TuiCanvas::drawText(int col, int row, const QString& text, int fg, int bg) {
    uint32_t fgc = (fg >= 0) ? (uint32_t(fg) & 0xFFFFFFu) : tui::ColorDefault;
    uint32_t bgc = (bg >= 0) ? (uint32_t(bg) & 0xFFFFFFu) : tui::ColorDefault;
    m_contentBuffer.putString(col, row, text, fgc, bgc);
    scheduleRender();
}

void TuiCanvas::drawCell(int col, int row, int ch, int fg, int bg) {
    uint32_t fgc = (fg >= 0) ? (uint32_t(fg) & 0xFFFFFFu) : tui::ColorDefault;
    uint32_t bgc = (bg >= 0) ? (uint32_t(bg) & 0xFFFFFFu) : tui::ColorDefault;
    m_contentBuffer.setCell(col, row, {uint32_t(ch), fgc, bgc, 0});
    scheduleRender();
}

bool TuiCanvas::clipsChildren() const { return true; }

void TuiCanvas::applyLayoutResults() {
    int parentAbsX = 0, parentAbsY = 0;
    if (auto* pi = qobject_cast<TuiItem*>(parent())) {
        parentAbsX = pi->x();
        parentAbsY = pi->y();
    }
    m_x = parentAbsX + int(YGNodeLayoutGetLeft(m_ygNode));
    m_y = parentAbsY + int(YGNodeLayoutGetTop(m_ygNode));
    m_width = int(YGNodeLayoutGetWidth(m_ygNode));
    m_height = int(YGNodeLayoutGetHeight(m_ygNode));

    int savedX = m_x, savedY = m_y;
    m_x = 0;
    m_y = 0;
    for (auto* child : m_children)
        child->applyLayoutResults();
    m_x = savedX;
    m_y = savedY;
}

void TuiCanvas::paint(tui::CellBuffer& buf, tui::ColorTier tier) {
    if (!isVisible() || width() <= 0 || height() <= 0) return;

    int w = width();
    int h = height();

    bool resized = (m_contentBuffer.cols() != w || m_contentBuffer.rows() != h);
    if (resized)
        m_contentBuffer.resize(w, h);

    // Paint declarative children on top of existing content.
    for (int i = 0; i < childCount(); ++i)
        paintSubTree(childAt(i), m_contentBuffer, tier);

    buf.blit(m_contentBuffer, 0, 0, x(), y(), w, h);
}

void TuiCanvas::paintSubTree(TuiItem* item, tui::CellBuffer& buf,
                              tui::ColorTier tier) {
    if (!item->isVisible()) return;
    item->paint(buf, tier);
    if (!item->clipsChildren())
        for (int i = 0; i < item->childCount(); ++i)
            paintSubTree(item->childAt(i), buf, tier);
}
