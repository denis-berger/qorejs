#include "label.h"

#include "tui/render/cell_buffer.h"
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
    uint32_t fg = (m_fg >= 0) ? (uint32_t(m_fg) & 0xFFFFFFu) : tui::ColorDefault;
    uint32_t bg = (m_bg >= 0) ? (uint32_t(m_bg) & 0xFFFFFFu) : tui::ColorDefault;
    // Clip text to the Yoga-computed label width so that a label whose
    // natural text width exceeds its allocated space cannot overwrite the
    // cells that belong to adjacent siblings.
    const int maxCol = (width() > 0) ? x() + width() : -1;
    buf.putString(x(), y(), m_text, fg, bg, 0, maxCol);
}
