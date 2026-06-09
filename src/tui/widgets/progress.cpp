#include "progress.h"

#include "tui/render/cell_buffer.h"
#include "tui/render/unicode_width.h"

#include <cmath>

namespace {

YGSize progressMeasureFunc(YGNodeConstRef, float, YGMeasureMode,
                           float, YGMeasureMode) {
    return {10.0f, 1.0f};
}

uint32_t firstCodepoint(const QString& s) {
    auto cps = tui::ucs4FromQString(s);
    return cps.isEmpty() ? U' ' : cps[0];
}

} // namespace

TuiProgress::TuiProgress(QObject* parent) : TuiItem(parent) {
    YGNodeSetMeasureFunc(yogaNode(), progressMeasureFunc);
}

qreal TuiProgress::value() const { return m_value; }
void TuiProgress::setValue(qreal v) {
    v = qBound(0.0, v, 1.0);
    if (qFuzzyCompare(m_value, v)) return;
    m_value = v;
    emit valueChanged();
    scheduleRender();
}

int TuiProgress::fg() const { return m_fg; }
void TuiProgress::setFg(int v) {
    if (m_fg == v) return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

int TuiProgress::bg() const { return m_bg; }
void TuiProgress::setBg(int v) {
    if (m_bg == v) return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

QString TuiProgress::filledChar() const { return m_filledChar; }
void TuiProgress::setFilledChar(const QString& v) {
    if (m_filledChar == v) return;
    m_filledChar = v;
    emit filledCharChanged();
    scheduleRender();
}

QString TuiProgress::emptyChar() const { return m_emptyChar; }
void TuiProgress::setEmptyChar(const QString& v) {
    if (m_emptyChar == v) return;
    m_emptyChar = v;
    emit emptyCharChanged();
    scheduleRender();
}

bool TuiProgress::showPercent() const { return m_showPercent; }
void TuiProgress::setShowPercent(bool v) {
    if (m_showPercent == v) return;
    m_showPercent = v;
    emit showPercentChanged();
    scheduleRender();
}

void TuiProgress::paint(tui::CellBuffer& buf, tui::ColorTier) {
    if (!isVisible() || width() <= 0) return;

    int w = width();
    // TODO: optional sub-cell precision. Whole-cell only today (quantizes to
    // 1/width). Add an opt-in `subCell` property: full = floor(m_value*w),
    // emit a partial-block ▏▎▍▌▋▊▉ in the boundary cell from the eighths
    // remainder. Must degrade to this whole-cell path when unicode:false
    // (partial blocks have no width-preserving ASCII fallback).
    int filledCols = static_cast<int>(std::round(m_value * w));

    uint32_t filledCp = firstCodepoint(m_filledChar);
    uint32_t emptyCp  = firstCodepoint(m_emptyChar);

    // Filled run -> Accent role, empty track -> Muted role; both fall back to
    // the (themed) base colors.
    tui::Style base  = themed(tui::Role::Base, m_fg, m_bg);
    tui::Style acc   = secondaryStyle(tui::Role::Accent, base);
    tui::Style mu    = mutedStyle(base);
    int fFg = acc.fg;
    int fBg = acc.bg;
    int eFg = mu.fg;
    int eBg = mu.bg;
    uint8_t fAttrs = uint8_t(acc.attrs);
    uint8_t eAttrs = uint8_t(mu.attrs);

    auto* p = beginPaint(buf);
    for (int c = 0; c < w; ++c) {
        bool filled = (c < filledCols);
        p->cell(c, 0, int(filled ? filledCp : emptyCp),
                filled ? fFg : eFg, filled ? fBg : eBg,
                filled ? fAttrs : eAttrs);
    }

    if (m_showPercent) {
        int pct = static_cast<int>(std::round(m_value * 100.0));
        QString pctStr = QString::number(pct) + QStringLiteral("%");
        int pctLen = pctStr.length();
        int startCol = (w - pctLen) / 2;
        if (startCol >= 0 && startCol + pctLen <= w) {
            auto cps = tui::ucs4FromQString(pctStr);
            for (int i = 0; i < cps.size(); ++i) {
                int c = startCol + i;
                bool filled = (c < filledCols);
                p->cell(c, 0, int(cps[i]), filled ? fFg : eFg,
                        filled ? fBg : eBg, filled ? fAttrs : eAttrs);
            }
        }
    }
}
