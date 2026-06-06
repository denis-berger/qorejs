#include "label.h"

#include "tui/render/unicode_width.h"

namespace {

YGSize labelMeasureFunc(YGNodeConstRef node, float, YGMeasureMode,
                        float, YGMeasureMode) {
    auto* label = static_cast<TuiLabel*>(YGNodeGetContext(node));
    if (!label || label->text().isEmpty()) return {0, 1};

    float w = 0;
    for (uint32_t cp : tui::ucs4FromQString(label->text())) {
        int cw = tui::charWidth(cp);
        if (cw > 0) w += cw;
    }
    return {w, 1.0f};
}

} // namespace

TuiLabel::TuiLabel(QObject* parent) : TuiItem(parent) {
    YGNodeSetMeasureFunc(yogaNode(), labelMeasureFunc);
}

QString TuiLabel::text() const { return m_text; }
void TuiLabel::setText(const QString& v) {
    if (m_text == v) return;
    m_text = v;
    YGNodeMarkDirty(yogaNode());
    emit textChanged();
    scheduleLayout();
}

int TuiLabel::fg() const { return m_fg; }
void TuiLabel::setFg(int v) {
    if (m_fg == v) return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

int TuiLabel::bg() const { return m_bg; }
void TuiLabel::setBg(int v) {
    if (m_bg == v) return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

void TuiLabel::paint(tui::CellBuffer& buf, tui::ColorTier) {
    if (!isVisible() || m_text.isEmpty()) return;
    // The painter offsets to x()/y() and clips to width(), so a label whose
    // natural text width exceeds its allocated space cannot overwrite the
    // cells that belong to adjacent siblings.
    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    beginPaint(buf)->text(0, 0, m_text, s.fg, s.bg, s.attrs);
}
