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

    uint32_t fg = (m_fg >= 0) ? (uint32_t(m_fg) & 0xFFFFFFu) : tui::ColorDefault;
    uint32_t bg = (m_bg >= 0) ? (uint32_t(m_bg) & 0xFFFFFFu) : tui::ColorDefault;

    int w = width();
    int filledCols = static_cast<int>(std::round(m_value * w));

    uint32_t filledCp = firstCodepoint(m_filledChar);
    uint32_t emptyCp  = firstCodepoint(m_emptyChar);

    uint8_t emptyAttrs = (m_bg >= 0) ? 0 : tui::AttrDim;

    for (int c = 0; c < w; ++c) {
        bool filled = (c < filledCols);
        buf.setCell(x() + c, y(), {
            filled ? filledCp : emptyCp,
            fg,
            bg,
            static_cast<uint8_t>(filled ? 0 : emptyAttrs)
        });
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
                buf.setCell(x() + c, y(), {
                    static_cast<uint32_t>(cps[i]),
                    fg,
                    bg,
                    static_cast<uint8_t>(filled ? 0 : emptyAttrs)
                });
            }
        }
    }
}
