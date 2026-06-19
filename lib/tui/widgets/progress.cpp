#include "progress.h"

#include "tui/render/cell-buffer.h"
#include "tui/render/unicode-width.h"
#include "tui/tui-glyphs.h"

#include <algorithm>
#include <cmath>

// -----------------------------------------------------------------------------

// Shared bar fill for both Progress paint paths (fast + appearance delegate).
// Draws `value` (0..1) of the w-cell row: full cells use `filledCp`, the rest
// `emptyCp`.  When `unicode` is true AND block fill is in use (filledCp == █),
// the boundary cell renders a partial left-block (eighth precision) so the bar
// advances in 8× finer steps; otherwise it quantizes to whole cells.
static void fillBar(TuiPainter* p, int w, qreal value,
                    uint32_t filledCp, uint32_t emptyCp,
                    int fFg, int fBg, uint8_t fAttrs,
                    int eFg, int eBg, uint8_t eAttrs,
                    bool unicode)
{
    double exact = qBound(0.0, value, 1.0) * w;
    bool subCell = unicode && filledCp == U'█';

    int full, eighths = 0;
    if (subCell) {
        full = static_cast<int>(std::floor(exact));
        eighths = static_cast<int>(std::round((exact - full) * 8.0));
        if (eighths >= 8) {
            ++full;
            eighths = 0;
        }
    } else {
        // Whole-cell fallback keeps the historical round-to-nearest behaviour.
        full = static_cast<int>(std::round(exact));
    }
    full = std::min(full, w);

    for (int c = 0; c < w; ++c) {
        if (c < full)
            p->cell(c, 0, int(filledCp), fFg, fBg, fAttrs);
        else if (subCell && c == full && eighths > 0)
            // Foreground block paints the covered fraction; the empty bg shows
            // through the uncovered remainder.
            p->cell(c, 0, int(tui::leftBlock(eighths)), fFg, eBg, fAttrs);
        else
            p->cell(c, 0, int(emptyCp), eFg, eBg, eAttrs);
    }
}

// -----------------------------------------------------------------------------

// C++ default appearance for the Model-B delegate path.
class TuiProgressAppearance : public TuiItem {
public:
    explicit TuiProgressAppearance(TuiProgress* host)
        : TuiItem(host), m_host(host) {
        YGNodeSetMeasureFunc(yogaNode(), measure);
    }

    static YGSize measure(YGNodeConstRef, float, YGMeasureMode,
                          float, YGMeasureMode) {
        return {10.0f, 1.0f};
    }

    void paint(tui::CellBuffer& buf, tui::ColorTier) override {
        if (!isVisible() || !m_host) return;
        drawBar(m_host, beginPaint(buf));
    }

    static void drawBar(TuiProgress* host, TuiPainter* p) {
        int w = host->width();
        if (w <= 0) return;

        auto cps = tui::ucs4FromQString(host->filledChar());
        uint32_t filledCp = cps.isEmpty() ? U' ' : cps[0];
        cps = tui::ucs4FromQString(host->emptyChar());
        uint32_t emptyCp  = cps.isEmpty() ? U' ' : cps[0];

        tui::Style base = host->themed(tui::Role::Base, host->fg(), host->bg());
        tui::Style acc  = host->secondaryStyle(tui::Role::Accent, base);
        tui::Style mu   = host->mutedStyle(base);
        int fFg = acc.fg;   int fBg = acc.bg;   uint8_t fAttrs = uint8_t(acc.attrs);
        int eFg = mu.fg;    int eBg = mu.bg;    uint8_t eAttrs = uint8_t(mu.attrs);

        fillBar(p, w, host->value(), filledCp, emptyCp,
                fFg, fBg, fAttrs, eFg, eBg, eAttrs, host->unicodeGlyphs());

        if (host->showPercent()) {
            int filledCols = static_cast<int>(std::round(host->value() * w));
            int pct = static_cast<int>(std::round(host->value() * 100.0));
            QString pctStr = QString::number(pct) + QStringLiteral("%");
            int pctLen = pctStr.length();
            int startCol = (w - pctLen) / 2;
            if (startCol >= 0 && startCol + pctLen <= w) {
                auto pcps = tui::ucs4FromQString(pctStr);
                for (int i = 0; i < pcps.size(); ++i) {
                    int c = startCol + i;
                    bool filled = (c < filledCols);
                    p->cell(c, 0, int(pcps[i]), filled ? fFg : eFg,
                            filled ? fBg : eBg, filled ? fAttrs : eAttrs);
                }
            }
        }
    }

    TuiProgress* m_host;
};

// -----------------------------------------------------------------------------
// Fast-path (inline) measure + paint

static YGSize progressMeasureFunc(YGNodeConstRef, float, YGMeasureMode,
                                  float, YGMeasureMode)
{
    return {10.0f, 1.0f};
}

// -----------------------------------------------------------------------------

TuiProgress::TuiProgress(QObject* parent)
    : TuiItem(parent)
{
    YGNodeSetMeasureFunc(yogaNode(), progressMeasureFunc);
}

// -----------------------------------------------------------------------------

qreal TuiProgress::value() const
{
    return m_value;
}

// -----------------------------------------------------------------------------

void TuiProgress::setValue(qreal v)
{
    v = qBound(0.0, v, 1.0);
    if (qFuzzyCompare(m_value, v))
        return;
    m_value = v;
    emit valueChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiProgress::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiProgress::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiProgress::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiProgress::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

QString TuiProgress::filledChar() const
{
    return m_filledChar;
}

// -----------------------------------------------------------------------------

void TuiProgress::setFilledChar(const QString& v)
{
    if (m_filledChar == v)
        return;
    m_filledChar = v;
    emit filledCharChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

QString TuiProgress::emptyChar() const
{
    return m_emptyChar;
}

// -----------------------------------------------------------------------------

void TuiProgress::setEmptyChar(const QString& v)
{
    if (m_emptyChar == v)
        return;
    m_emptyChar = v;
    emit emptyCharChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

bool TuiProgress::showPercent() const
{
    return m_showPercent;
}

// -----------------------------------------------------------------------------

void TuiProgress::setShowPercent(bool v)
{
    if (m_showPercent == v)
        return;
    m_showPercent = v;
    emit showPercentChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

TuiItem* TuiProgress::createDefaultAppearance()
{
    return new TuiProgressAppearance(this);
}

// -----------------------------------------------------------------------------

void TuiProgress::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    if (m_appearance)
        return;
    if (!isVisible() || width() <= 0)
        return;

    int w = width();

    auto cps = tui::ucs4FromQString(m_filledChar);
    uint32_t filledCp = cps.isEmpty() ? U' ' : cps[0];
    cps = tui::ucs4FromQString(m_emptyChar);
    uint32_t emptyCp  = cps.isEmpty() ? U' ' : cps[0];

    tui::Style base = themed(tui::Role::Base, m_fg, m_bg);
    tui::Style acc  = secondaryStyle(tui::Role::Accent, base);
    tui::Style mu   = mutedStyle(base);
    int fFg = acc.fg;   int fBg = acc.bg;   uint8_t fAttrs = uint8_t(acc.attrs);
    int eFg = mu.fg;    int eBg = mu.bg;    uint8_t eAttrs = uint8_t(mu.attrs);

    auto* p = beginPaint(buf);
    fillBar(p, w, m_value, filledCp, emptyCp,
            fFg, fBg, fAttrs, eFg, eBg, eAttrs, unicodeGlyphs());

    if (m_showPercent) {
        int filledCols = static_cast<int>(std::round(m_value * w));
        int pct = static_cast<int>(std::round(m_value * 100.0));
        QString pctStr = QString::number(pct) + QStringLiteral("%");
        int pctLen = pctStr.length();
        int startCol = (w - pctLen) / 2;
        if (startCol >= 0 && startCol + pctLen <= w) {
            auto pcps = tui::ucs4FromQString(pctStr);
            for (int i = 0; i < pcps.size(); ++i) {
                int c = startCol + i;
                bool filled = (c < filledCols);
                p->cell(c, 0, int(pcps[i]), filled ? fFg : eFg,
                        filled ? fBg : eBg, filled ? fAttrs : eAttrs);
            }
        }
    }
}
