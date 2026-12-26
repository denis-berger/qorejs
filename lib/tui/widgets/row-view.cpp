#include "row-view.h"

#include "tui/input/key.h"

// -----------------------------------------------------------------------------

TuiRowView::TuiRowView(QObject* parent)
    : TuiItem(parent)
{
    useLookMeasure();
}

// -----------------------------------------------------------------------------

void TuiRowView::setCurrentIndex(int v)
{
    const int rows = rowCount();
    m_wantedIndex = v >= rows && (rows == 0 || !isComplete()) ? v : -1;
    makeCurrent(v);
}

// -----------------------------------------------------------------------------

void TuiRowView::moveTo(int index)
{
    m_wantedIndex = -1;
    makeCurrent(index);
}

// -----------------------------------------------------------------------------

void TuiRowView::makeCurrent(int index)
{
    index = qBound(0, index, qMax(0, rowCount() - 1));
    if (m_currentIndex == index)
        return;
    m_currentIndex = index;
    fitWindow();
    scheduleRender();
    emitCurrentChanged();
}

// -----------------------------------------------------------------------------

bool TuiRowView::fitCurrentIndex()
{
    const int rows = rowCount();
    int index = m_currentIndex;
    if (m_wantedIndex >= 0 && rows > 0) {
        index = m_wantedIndex;
        m_wantedIndex = -1;
    }
    index = qBound(0, index, qMax(0, rows - 1));
    const bool moved = index != m_currentIndex;
    m_currentIndex = index;
    fitWindow();
    return moved;
}

// -----------------------------------------------------------------------------

void TuiRowView::fitWindow()
{
    const int visible = visibleRows();
    if (visible <= 0)
        return;     // no layout yet
    if (m_currentIndex < m_scrollOffset)
        m_scrollOffset = m_currentIndex;
    else if (m_currentIndex >= m_scrollOffset + visible)
        m_scrollOffset = m_currentIndex - visible + 1;
    // No empty lines below the last row while there are rows above the first one.
    m_scrollOffset = qBound(0, m_scrollOffset, qMax(0, rowCount() - visible));
}

// -----------------------------------------------------------------------------

void TuiRowView::applyLayoutResults()
{
    TuiItem::applyLayoutResults();
    if (isVisible())
        fitWindow();
}

// -----------------------------------------------------------------------------

void TuiRowView::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiRowView::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiRowView::setSelectedFg(int v)
{
    if (m_selectedFg == v)
        return;
    m_selectedFg = v;
    emit selectedFgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiRowView::setSelectedBg(int v)
{
    if (m_selectedBg == v)
        return;
    m_selectedBg = v;
    emit selectedBgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

tui::Style TuiRowView::rowStyleOf(int index) const
{
    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    if (index != m_currentIndex)
        return s;
    const tui::Style sel = themed(tui::Role::Selection, m_selectedFg, m_selectedBg);
    if (sel.fg >= 0)
        s.fg = sel.fg;
    if (sel.bg >= 0)
        s.bg = sel.bg;
    s.attrs |= sel.attrs;
    // The Selection role gives the colors: Focus only adds attributes, reverse if there
    // is no such role.
    if (hasActiveFocus()) {
        const tui::Style f = roleStyle(tui::Role::Focus);
        const bool defined = f.fg >= 0 || f.bg >= 0 || f.attrs != 0;
        s.attrs |= defined ? f.attrs : int(tui::AttrReverse);
    }
    return s;
}

// -----------------------------------------------------------------------------

QVariantMap TuiRowView::rowStyle(int index) const
{
    const tui::Style s = rowStyleOf(index);
    return {{QStringLiteral("fg"), s.fg}, {QStringLiteral("bg"), s.bg},
            {QStringLiteral("attrs"), s.attrs}};
}

// -----------------------------------------------------------------------------

YGSize TuiRowView::measureLook(const tui::MeasureConstraint& c)
{
    // Clamped, so that the widget scrolls its rows and cuts them, instead of growing
    // out of what it is in.
    return tui::scrollMeasureSize(float(rowWidth()), float(rowCount() + headerRows()),
                                  scrollFillWidth(), scrollFillHeight(), c);
}

// -----------------------------------------------------------------------------

void TuiRowView::drawLook(TuiPainter* p)
{
    const int header = headerRows();
    if (header > 0)
        drawHeader(p);
    const int rows = rowCount();
    const tui::Style plain = rowStyleOf(-1);
    const QRect seen = p->visibleRect();
    for (int line = qMax(header, seen.top()); line <= seen.bottom(); ++line) {
        const int index = m_scrollOffset + line - header;
        if (index >= rows)
            break;
        drawRow(p, line, index, index == m_currentIndex ? rowStyleOf(index) : plain);
    }
}

// -----------------------------------------------------------------------------

bool TuiRowView::keyEvent(const tui::KeyEvent& e)
{
    const int page = qMax(1, visibleRows());
    switch (e.key) {
    case tui::Up:       moveTo(m_currentIndex - 1); return true;
    case tui::Down:     moveTo(m_currentIndex + 1); return true;
    case tui::Home:     moveTo(0); return true;
    case tui::End:      moveTo(rowCount() - 1); return true;
    case tui::PageUp:   moveTo(m_currentIndex - page); return true;
    case tui::PageDown: moveTo(m_currentIndex + page); return true;
    case tui::Enter:    rowEntered(); return true;
    default:
        break;
    }
    return TuiItem::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiRowView::mousePressEvent(TuiMouseEvent* ev)
{
    if (!isLeftPress(ev))
        return;
    const QRect area = lookRect();
    const int line = ev->y() - area.y() - headerRows();
    const int index = m_scrollOffset + line;
    if (line >= 0 && line < visibleRows() && index < rowCount())
        rowPressed(index, ev->x() - area.x());
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

void TuiRowView::wheelEvent(TuiMouseEvent* ev)
{
    if (ev->wheelDelta() > 0)
        moveTo(m_currentIndex - 3);
    else if (ev->wheelDelta() < 0)
        moveTo(m_currentIndex + 3);
    ev->setAccepted(true);
}
