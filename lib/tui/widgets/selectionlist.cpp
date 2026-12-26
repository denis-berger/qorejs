#include "selectionlist.h"

#include "tui/input/key.h"
#include "tui/render/unicode-width.h"
#include "tui/tui-glyphs.h"

#include <QPointer>

#include <algorithm>

// -----------------------------------------------------------------------------

static const int kGlyphCols = 4;  // "[x] "

// -----------------------------------------------------------------------------

TuiSelectionList::TuiSelectionList(QObject* parent)
    : TuiRowView(parent)
{
}

// -----------------------------------------------------------------------------

QStringList TuiSelectionList::model() const
{
    return m_model;
}

// -----------------------------------------------------------------------------

void TuiSelectionList::setModel(const QStringList& v)
{
    if (m_model == v)
        return;
    const int oldCount = m_model.size();
    const QStringList oldItems = selectedItems();
    m_model = v;

    // Selection indices no longer valid past the new size are dropped.
    m_selected.removeIf([this](int i) { return i >= m_model.size(); });
    const bool moved = fitCurrentIndex();
    lookChanged();

    emit modelChanged();
    if (m_model.size() != oldCount)
        emit countChanged();
    if (selectedItems() != oldItems)
        emit selectionChanged();
    if (moved)
        emit currentIndexChanged();
}

// -----------------------------------------------------------------------------

QList<int> TuiSelectionList::selectedIndexes() const
{
    QList<int> out(m_selected.begin(), m_selected.end());
    std::sort(out.begin(), out.end());
    return out;
}

// -----------------------------------------------------------------------------

QStringList TuiSelectionList::selectedItems() const
{
    QStringList out;
    for (int i : selectedIndexes())
        out << m_model[i];
    return out;
}

// -----------------------------------------------------------------------------

bool TuiSelectionList::isSelected(int index) const
{
    return m_selected.contains(index);
}

// -----------------------------------------------------------------------------

void TuiSelectionList::toggle(int index)
{
    if (index < 0 || index >= m_model.size())
        return;
    if (m_selected.contains(index))
        m_selected.remove(index);
    else
        m_selected.insert(index);
    emit selectionChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiSelectionList::selectAll()
{
    if (m_selected.size() == m_model.size())
        return;
    m_selected.clear();
    for (int i = 0; i < m_model.size(); ++i)
        m_selected.insert(i);
    emit selectionChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiSelectionList::clearSelection()
{
    if (m_selected.isEmpty())
        return;
    m_selected.clear();
    emit selectionChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiSelectionList::rowWidth() const
{
    int width = 0;
    for (const QString& item : m_model)
        width = qMax(width, tui::textWidth(item));
    return m_model.isEmpty() ? 0 : kGlyphCols + width;
}

// -----------------------------------------------------------------------------

void TuiSelectionList::drawRow(TuiPainter* p, int line, int index, const tui::Style& style)
{
    p->text(0, line, isSelected(index) ? resolvedToggleOn() : resolvedToggleOff(),
            style.fg, style.bg, style.attrs);
    p->text(kGlyphCols - 1, line, QLatin1Char(' ') + m_model.at(index),
            style.fg, style.bg, style.attrs);
}

// -----------------------------------------------------------------------------

bool TuiSelectionList::keyEvent(const tui::KeyEvent& e)
{
    if (e.key == 0x20) {    // Space
        toggle(m_currentIndex);
        return true;
    }
    return TuiRowView::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiSelectionList::rowPressed(int index, int)
{
    const QPointer<TuiSelectionList> guard(this);
    moveTo(index);
    if (guard)
        toggle(index);
}
