#include "tui_item.h"

#include "tui_screen.h"
#include "tui/render/ansi_emitter.h"
#include "tui/render/cell_buffer.h"

TuiItem::TuiItem(QObject* parent) : QObject(parent) {}
TuiItem::~TuiItem() = default;

int  TuiItem::x() const { return m_x; }
void TuiItem::setX(int v) { if (m_x != v) { m_x = v; emit xChanged(); scheduleRender(); } }
int  TuiItem::y() const { return m_y; }
void TuiItem::setY(int v) { if (m_y != v) { m_y = v; emit yChanged(); scheduleRender(); } }
int  TuiItem::width() const { return m_width; }
void TuiItem::setWidth(int v) { if (m_width != v) { m_width = v; emit widthChanged(); scheduleRender(); } }
int  TuiItem::height() const { return m_height; }
void TuiItem::setHeight(int v) { if (m_height != v) { m_height = v; emit heightChanged(); scheduleRender(); } }
bool TuiItem::isVisible() const { return m_visible; }
void TuiItem::setVisible(bool v) { if (m_visible != v) { m_visible = v; emit visibleChanged(); scheduleRender(); } }

QQmlListProperty<TuiItem> TuiItem::children() {
    return {this, this, &appendChild, &childCountCb, &childAtCb, nullptr};
}

int      TuiItem::childCount() const { return m_children.size(); }
TuiItem* TuiItem::childAt(int i) const { return m_children.at(i); }

void TuiItem::classBegin() {}
void TuiItem::componentComplete() { m_complete = true; }

void TuiItem::paint(tui::CellBuffer&, tui::ColorTier) {}

void TuiItem::appendChild(QQmlListProperty<TuiItem>* list, TuiItem* item) {
    static_cast<TuiItem*>(list->data)->m_children.append(item);
}

qsizetype TuiItem::childCountCb(QQmlListProperty<TuiItem>* list) {
    return static_cast<TuiItem*>(list->data)->m_children.size();
}

TuiItem* TuiItem::childAtCb(QQmlListProperty<TuiItem>* list, qsizetype index) {
    return static_cast<TuiItem*>(list->data)->m_children.at(index);
}

TuiScreen* TuiItem::findScreen() const {
    const QObject* p = parent();
    while (p) {
        if (auto* s = qobject_cast<const TuiScreen*>(p))
            return const_cast<TuiScreen*>(s);
        p = p->parent();
    }
    return nullptr;
}

void TuiItem::scheduleRender() {
    if (TuiScreen* s = findScreen()) s->scheduleRender();
}
