#include "list.h"

#include "tui/render/unicode-width.h"
#include "tui/tui-glyphs.h"

// -----------------------------------------------------------------------------

TuiList::TuiList(QObject* parent)
    : TuiRowView(parent)
{
}

// -----------------------------------------------------------------------------

QStringList TuiList::model() const
{
    return m_model;
}

// -----------------------------------------------------------------------------

void TuiList::setModel(const QStringList& v)
{
    if (m_model == v)
        return;
    const int oldCount = m_model.size();
    m_model = v;
    const bool moved = fitCurrentIndex();
    lookChanged();

    emit modelChanged();
    if (m_model.size() != oldCount)
        emit countChanged();
    if (moved)
        emit currentIndexChanged();
    emit currentItemChanged();
}

// -----------------------------------------------------------------------------

QString TuiList::currentItem() const
{
    return m_model.value(m_currentIndex);
}

// -----------------------------------------------------------------------------

void TuiList::emitCurrentChanged()
{
    emit currentIndexChanged();
    emit currentItemChanged();
}

// -----------------------------------------------------------------------------

QString TuiList::prefix() const
{
    return m_prefix;
}

// -----------------------------------------------------------------------------

void TuiList::setPrefix(const QString& v)
{
    m_prefixExplicit = true;
    if (m_prefix == v)
        return;
    m_prefix = v;
    lookChanged();
    emit prefixChanged();
}

// -----------------------------------------------------------------------------

QVariantList TuiList::highlightRanges() const { return m_highlightRanges; }

void TuiList::setHighlightRanges(const QVariantList& v)
{
    if (m_highlightRanges == v)
        return;
    m_highlightRanges = v;
    emit highlightRangesChanged();
    scheduleRender();
}

int  TuiList::highlightFg() const { return m_highlightFg; }
void TuiList::setHighlightFg(int v)
{
    if (m_highlightFg == v) return;
    m_highlightFg = v;
    emit highlightFgChanged();
    scheduleRender();
}

int  TuiList::highlightBg() const { return m_highlightBg; }
void TuiList::setHighlightBg(int v)
{
    if (m_highlightBg == v) return;
    m_highlightBg = v;
    emit highlightBgChanged();
    scheduleRender();
}

int  TuiList::highlightAttrs() const { return m_highlightAttrs; }
void TuiList::setHighlightAttrs(int v)
{
    if (m_highlightAttrs == v) return;
    m_highlightAttrs = v;
    emit highlightAttrsChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiList::rowWidth() const
{
    int width = 0;
    for (const QString& item : m_model)
        width = qMax(width, tui::textWidth(item));
    return tui::textWidth(m_prefix) + width;
}

// -----------------------------------------------------------------------------

void TuiList::drawRow(TuiPainter* p, int line, int index, const tui::Style& style)
{
    // An explicit `prefix` wins; otherwise the Marker glyph role supplies a 1-cell
    // marker + a space (so it takes the cells of the default prefix and the text
    // column is the same -- no relayout).
    const int prefixWidth = tui::textWidth(m_prefix);
    QString prefix(prefixWidth, QLatin1Char(' '));
    if (index == m_currentIndex)
        prefix = m_prefixExplicit
            ? m_prefix
            : tui::marker(glyphPreset(tui::Glyph::Marker), unicodeGlyphs()) + QLatin1Char(' ');
    p->text(0, line, prefix, style.fg, style.bg, style.attrs);

    // Matched-character highlight for this row (positions index-aligned to
    // model). Each position becomes a length-1 span over the row's style.
    QList<TuiPainter::StyleSpan> spans;
    const QVariantList positions = m_highlightRanges.value(index).toList();
    spans.reserve(positions.size());
    for (const QVariant& position : positions)
        spans.append({position.toInt(), 1, m_highlightFg, m_highlightBg, m_highlightAttrs});
    p->styledText(prefixWidth, line, m_model.at(index), style, spans);
}
