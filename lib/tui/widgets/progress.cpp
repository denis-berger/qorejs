#include "progress.h"

#include "tui/render/unicode-width.h"
#include "tui/tui-glyphs.h"

#include <algorithm>
#include <cmath>

// -----------------------------------------------------------------------------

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

// The character of a cell of the bar. One that takes two cells is none.
static uint32_t barChar(const QString& text, char32_t standard)
{
    const QVector<uint32_t> cps = tui::ucs4FromQString(text);
    if (cps.isEmpty())
        return U' ';
    return tui::charWidth(cps.first()) == 1 ? cps.first() : standard;
}

// -----------------------------------------------------------------------------

TuiProgress::TuiProgress(QObject* parent)
    : TuiItem(parent)
{
    useLookMeasure();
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

YGSize TuiProgress::measureLook(const tui::MeasureConstraint&)
{
    return {10.0f, 1.0f};
}

// -----------------------------------------------------------------------------

void TuiProgress::drawLook(TuiPainter* p)
{
    const int w = p->width();
    const tui::Style base = themed(tui::Role::Base, m_fg, m_bg);
    const tui::Style fill = secondaryStyle(tui::Role::Accent, base);
    const tui::Style track = mutedStyle(base);
    fillBar(p, w, m_value, barChar(m_filledChar, U'█'), barChar(m_emptyChar, U'░'),
            fill.fg, fill.bg, uint8_t(fill.attrs), track.fg, track.bg, uint8_t(track.attrs),
            unicodeGlyphs());

    if (!m_showPercent)
        return;
    const QString percent = QString::number(int(std::round(m_value * 100.0))) + QLatin1Char('%');
    const int filled = int(std::round(m_value * w));
    const int start = (w - int(percent.length())) / 2;
    if (percent.length() > w)
        return;
    for (int i = 0; i < percent.length(); ++i) {
        const tui::Style& s = start + i < filled ? fill : track;
        p->cell(start + i, 0, percent.at(i).unicode(), s.fg, s.bg, s.attrs);
    }
}
