#include "label.h"

#include "tui/render/unicode_width.h"

// C++ default appearance for the Model-B delegate path.
class TuiLabelAppearance : public TuiItem {
public:
    explicit TuiLabelAppearance(TuiLabel* host)
        : TuiItem(host), m_host(host) {
        YGNodeSetMeasureFunc(yogaNode(), measure);
    }

    static YGSize measure(YGNodeConstRef node, float, YGMeasureMode,
                          float, YGMeasureMode) {
        auto* a = static_cast<TuiLabelAppearance*>(YGNodeGetContext(node));
        if (!a || !a->m_host || a->m_host->text().isEmpty()) return {0, 1};
        float w = 0;
        for (uint32_t cp : tui::ucs4FromQString(a->m_host->text())) {
            int cw = tui::charWidth(cp);
            if (cw > 0) w += cw;
        }
        return {w, 1.0f};
    }

    void paint(tui::CellBuffer& buf, tui::ColorTier) override {
        if (!isVisible() || !m_host || m_host->text().isEmpty()) return;
        tui::Style s = themed(tui::Role::Base, m_host->fg(), m_host->bg());
        beginPaint(buf)->text(0, 0, m_host->text(), s.fg, s.bg, s.attrs);
    }

    TuiLabel* m_host;
};

// --- Fast-path (inline) measure + paint -------------------------------------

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
    if (m_appearance) {
        markAppearanceDirty();
    } else {
        YGNodeMarkDirty(yogaNode());
        scheduleLayout();
    }
    emit textChanged();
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

TuiItem* TuiLabel::createDefaultAppearance() { return new TuiLabelAppearance(this); }

void TuiLabel::paint(tui::CellBuffer& buf, tui::ColorTier) {
    if (m_appearance) return;
    if (!isVisible() || m_text.isEmpty()) return;
    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    beginPaint(buf)->text(0, 0, m_text, s.fg, s.bg, s.attrs);
}
