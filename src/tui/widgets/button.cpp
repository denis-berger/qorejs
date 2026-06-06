#include "button.h"

#include "tui/render/cell_buffer.h"
#include "tui/render/unicode_width.h"
#include "tui/input/key.h"

namespace {

YGSize buttonMeasureFunc(YGNodeConstRef node, float, YGMeasureMode,
                         float, YGMeasureMode) {
    auto* btn = static_cast<TuiButton*>(YGNodeGetContext(node));
    if (!btn || btn->text().isEmpty()) return {4, 1};

    float w = 4; // "[ " + " ]"
    for (uint32_t cp : tui::ucs4FromQString(btn->text())) {
        int cw = tui::charWidth(cp);
        if (cw > 0) w += cw;
    }
    return {w, 1.0f};
}

} // namespace

TuiButton::TuiButton(QObject* parent) : TuiItem(parent) {
    YGNodeSetMeasureFunc(yogaNode(), buttonMeasureFunc);
}

QString TuiButton::text() const { return m_text; }
void TuiButton::setText(const QString& v) {
    if (m_text == v) return;
    m_text = v;
    YGNodeMarkDirty(yogaNode());
    emit textChanged();
    scheduleLayout();
}

int TuiButton::fg() const { return m_fg; }
void TuiButton::setFg(int v) {
    if (m_fg == v) return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

int TuiButton::bg() const { return m_bg; }
void TuiButton::setBg(int v) {
    if (m_bg == v) return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

void TuiButton::paint(tui::CellBuffer& buf, tui::ColorTier) {
    if (!isVisible()) return;

    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    if (hasActiveFocus()) s = focusStyle(s);

    // The painter offsets to x()/y() and clips to width(); item-local columns.
    auto* p = beginPaint(buf);
    p->text(0, 0, QStringLiteral("[ "), s.fg, s.bg, s.attrs);
    int col = 2;
    for (uint32_t cp : tui::ucs4FromQString(m_text)) {
        int cw = tui::charWidth(cp);
        if (cw > 0) col += cw;
    }
    p->text(2, 0, m_text, s.fg, s.bg, s.attrs);
    p->text(col, 0, QStringLiteral(" ]"), s.fg, s.bg, s.attrs);
}

bool TuiButton::keyEvent(int key, const QString& text) {
    if (key == tui::Enter || key == 0x20) {
        emit clicked();
        return true;
    }
    return TuiItem::keyEvent(key, text);
}

void TuiButton::mousePressEvent(TuiMouseEvent* ev) {
    emit clicked();
    ev->setAccepted(true);
}
