#include "checkbox.h"

#include "tui/render/cell_buffer.h"
#include "tui/render/unicode_width.h"
#include "tui/input/key.h"

namespace {

YGSize checkboxMeasureFunc(YGNodeConstRef node, float, YGMeasureMode,
                           float, YGMeasureMode) {
    auto* cb = static_cast<TuiCheckbox*>(YGNodeGetContext(node));
    if (!cb) return {5, 1};

    float w = 5; // "[✓] " = 4 chars + 1 space
    for (uint32_t cp : tui::ucs4FromQString(cb->text())) {
        int cw = tui::charWidth(cp);
        if (cw > 0) w += cw;
    }
    return {w, 1.0f};
}

} // namespace

TuiCheckbox::TuiCheckbox(QObject* parent) : TuiItem(parent) {
    YGNodeSetMeasureFunc(yogaNode(), checkboxMeasureFunc);
}

QString TuiCheckbox::text() const { return m_text; }
void TuiCheckbox::setText(const QString& v) {
    if (m_text == v) return;
    m_text = v;
    YGNodeMarkDirty(yogaNode());
    emit textChanged();
    scheduleLayout();
}

bool TuiCheckbox::checked() const { return m_checked; }
void TuiCheckbox::setChecked(bool v) {
    if (m_checked == v) return;
    m_checked = v;
    emit checkedChanged();
    scheduleRender();
}

int TuiCheckbox::fg() const { return m_fg; }
void TuiCheckbox::setFg(int v) {
    if (m_fg == v) return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

int TuiCheckbox::bg() const { return m_bg; }
void TuiCheckbox::setBg(int v) {
    if (m_bg == v) return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

void TuiCheckbox::paint(tui::CellBuffer& buf, tui::ColorTier) {
    if (!isVisible()) return;

    uint32_t fg = (m_fg >= 0) ? (uint32_t(m_fg) & 0xFFFFFFu) : tui::ColorDefault;
    uint32_t bg = (m_bg >= 0) ? (uint32_t(m_bg) & 0xFFFFFFu) : tui::ColorDefault;
    uint8_t attrs = hasActiveFocus() ? tui::AttrReverse : 0;

    int maxCol = (width() > 0) ? x() + width() : -1;

    QString indicator = m_checked ? QStringLiteral("[✓] ") : QStringLiteral("[ ] ");
    int col = buf.putString(x(), y(), indicator, fg, bg, attrs, maxCol);
    buf.putString(col, y(), m_text, fg, bg, attrs, maxCol);
}

bool TuiCheckbox::keyEvent(int key, const QString& text) {
    if (key == tui::Enter || key == 0x20) {
        toggle();
        return true;
    }
    return TuiItem::keyEvent(key, text);
}

void TuiCheckbox::mousePressEvent(TuiMouseEvent* ev) {
    toggle();
    ev->setAccepted(true);
}

void TuiCheckbox::toggle() {
    m_checked = !m_checked;
    emit checkedChanged();
    emit toggled();
    scheduleRender();
}
