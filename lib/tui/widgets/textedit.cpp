#include "textedit.h"
#include "text-cursor.h"

#include "tui/input/key.h"

#include <QPointer>

#include <utility>

// -----------------------------------------------------------------------------

TuiTextEdit::TuiTextEdit(QObject* parent)
    : TuiItem(parent)
{
    useLookMeasure();
    setAcceptsTab(true);
}

// -----------------------------------------------------------------------------

QString TuiTextEdit::text() const
{
    return m_lines.join(QLatin1Char('\n'));
}

// -----------------------------------------------------------------------------

void TuiTextEdit::setText(const QString& v)
{
    QString text = v;
    text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    const QStringList lines = text.split(QLatin1Char('\n'));
    if (m_lines == lines)
        return;
    const int oldCount = m_lines.size();
    m_lines = lines;
    const int row = qMin(m_cursorRow, int(m_lines.size()) - 1);
    edited(oldCount, row, m_cursorCol);
}

// -----------------------------------------------------------------------------

int TuiTextEdit::lineCount() const
{
    return m_lines.size();
}

// -----------------------------------------------------------------------------

int TuiTextEdit::cursorRow() const
{
    return m_cursorRow;
}

// -----------------------------------------------------------------------------

int TuiTextEdit::cursorCol() const
{
    return m_cursorCol;
}

// -----------------------------------------------------------------------------

bool TuiTextEdit::readOnly() const
{
    return m_readOnly;
}

// -----------------------------------------------------------------------------

void TuiTextEdit::setReadOnly(bool v)
{
    if (m_readOnly == v)
        return;
    m_readOnly = v;
    emit readOnlyChanged();
    emit acceptsTabChanged();
}

// -----------------------------------------------------------------------------

bool TuiTextEdit::overwriteMode() const
{
    return m_overwriteMode;
}

// -----------------------------------------------------------------------------

void TuiTextEdit::setOverwriteMode(bool v)
{
    if (m_overwriteMode == v)
        return;
    m_overwriteMode = v;
    emit overwriteModeChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiTextEdit::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiTextEdit::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiTextEdit::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiTextEdit::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

QStringList TuiTextEdit::lines() const
{
    return m_lines;
}

// -----------------------------------------------------------------------------

int TuiTextEdit::textCells() const
{
    int width = 0;
    for (const QString& line : m_lines)
        width = qMax(width, tui::textWidth(line));
    return width;
}

// -----------------------------------------------------------------------------

YGSize TuiTextEdit::measureLook(const tui::MeasureConstraint& c)
{
    // One more for the cursor behind the longest line.
    return tui::scrollMeasureSize(float(textCells() + 1), float(m_lines.size()),
                                  scrollFillWidth(), scrollFillHeight(), c);
}

// -----------------------------------------------------------------------------

void TuiTextEdit::drawLook(TuiPainter* p)
{
    const tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    p->fill(' ', s.fg, s.bg);  // blank the viewport
    const QRect seen = p->visibleRect();
    for (int row = seen.top(); row <= seen.bottom(); ++row) {
        if (m_scrollOffset + row >= m_lines.size())
            break;
        p->text(-m_scrollCol, row, m_lines.at(m_scrollOffset + row), s.fg, s.bg, s.attrs);
    }

    // Synthetic cursor cell — OR-merge attrs via the painter.
    if (hasActiveFocus() && !hardwareCursorActive())
        p->modifyAttrs(cursorCell() - m_scrollCol, m_cursorRow - m_scrollOffset,
                       m_overwriteMode ? tui::AttrReverse : tui::AttrUnderline);
}

// -----------------------------------------------------------------------------

int TuiTextEdit::cursorCell() const
{
    return tui::cellsBetween(m_lines.at(m_cursorRow), 0, m_cursorCol);
}

// -----------------------------------------------------------------------------

void TuiTextEdit::applyLayoutResults()
{
    TuiItem::applyLayoutResults();
    if (isVisible())
        fitView();
}

// -----------------------------------------------------------------------------

void TuiTextEdit::fitView()
{
    const QSize view = lookRect().size();
    if (view.isEmpty())
        return;     // no layout yet
    // No further than the text goes, then as little as shows the cursor.
    m_scrollOffset = qBound(0, m_scrollOffset, qMax(0, int(m_lines.size()) - view.height()));
    if (m_cursorRow < m_scrollOffset)
        m_scrollOffset = m_cursorRow;
    else if (m_cursorRow >= m_scrollOffset + view.height())
        m_scrollOffset = m_cursorRow - view.height() + 1;

    if (m_scrollCol > 0)
        m_scrollCol = qBound(0, m_scrollCol, qMax(0, textCells() + 1 - view.width()));
    const int cell = cursorCell();
    const int end = cell + qMin(tui::cellsAt(m_lines.at(m_cursorRow), m_cursorCol), view.width());
    if (cell < m_scrollCol)
        m_scrollCol = end <= view.width() ? 0 : cell;
    else if (end > m_scrollCol + view.width())
        m_scrollCol = end - view.width();
}

// -----------------------------------------------------------------------------

void TuiTextEdit::publishCursor()
{
    const bool newRow = std::exchange(m_shownRow, m_cursorRow) != m_cursorRow;
    const bool newCol = std::exchange(m_shownCol, m_cursorCol) != m_cursorCol;
    const QPointer<TuiTextEdit> guard(this);
    if (newRow)
        emit cursorRowChanged();
    if (guard && newCol)
        emit cursorColChanged();
}

// -----------------------------------------------------------------------------

void TuiTextEdit::moveTo(int row, int col, int goal)
{
    m_cursorRow = row;
    m_cursorCol = col;
    m_goalCell = goal;
    fitView();
    scheduleRender();
    publishCursor();
}

// -----------------------------------------------------------------------------

void TuiTextEdit::moveRows(int rows)
{
    const int row = qBound(0, m_cursorRow + rows, int(m_lines.size()) - 1);
    if (row == m_cursorRow)
        return;
    const int goal = m_goalCell >= 0 ? m_goalCell : cursorCell();
    moveTo(row, tui::positionAtCell(m_lines.at(row), 0, goal), goal);
}

// -----------------------------------------------------------------------------

void TuiTextEdit::edited(int oldCount, int row, int col)
{
    m_cursorRow = row;
    m_cursorCol = tui::validPosition(m_lines.at(row), col);
    m_goalCell = -1;
    fitView();
    lookChanged();
    const QPointer<TuiTextEdit> guard(this);
    emit textChanged();
    if (guard && m_lines.size() != oldCount)
        emit lineCountChanged();
    if (guard)
        publishCursor();
}

// -----------------------------------------------------------------------------

void TuiTextEdit::mousePressEvent(TuiMouseEvent* ev)
{
    if (!isLeftPress(ev))
        return;
    ev->setAccepted(true);
    const QRect area = lookRect();
    const int row = m_scrollOffset + ev->y() - area.y();
    if (ev->y() < area.y() || ev->y() > area.bottom() || row >= m_lines.size())
        return;
    const int cell = m_scrollCol + qMax(0, ev->x() - area.x());
    moveTo(row, tui::positionAtCell(m_lines.at(row), 0, cell));
}

// -----------------------------------------------------------------------------

void TuiTextEdit::wheelEvent(TuiMouseEvent* ev)
{
    // The view follows the cursor, so that moves.
    ev->setAccepted(true);
    if (ev->wheelDelta() != 0)
        moveRows(ev->wheelDelta() > 0 ? -3 : 3);
}

// -----------------------------------------------------------------------------

bool TuiTextEdit::cursorInfo(int& col, int& row, int& shapeCode) const
{
    if (!isVisible() || !hasActiveFocus())
        return false;
    const QRect area = lookRect();
    const QPoint at(area.x() + cursorCell() - m_scrollCol, area.y() + m_cursorRow - m_scrollOffset);
    if (!area.contains(at))
        return false;
    col = at.x();
    row = at.y();
    shapeCode = m_overwriteMode ? 1 : 5;  // blinking block / blinking bar
    return true;
}

// -----------------------------------------------------------------------------

bool TuiTextEdit::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    const int count = m_lines.size();
    const int row = m_cursorRow;
    const int col = m_cursorCol;
    const int size = m_lines.at(row).size();
    const int page = qMax(1, lookRect().height());

    // Navigation keys work in both normal and readOnly mode.  They are owned
    // by the widget even at a boundary (no directional-focus escape).
    switch (key) {
    case tui::Up:       moveRows(-1); return true;
    case tui::Down:     moveRows(1); return true;
    case tui::PageUp:   moveRows(-page); return true;
    case tui::PageDown: moveRows(page); return true;
    case tui::Home:     moveTo(row, 0); return true;
    case tui::End:      moveTo(row, size); return true;
    case tui::Left:
        if (col > 0)
            moveTo(row, tui::positionBefore(m_lines.at(row), col));
        else if (row > 0)
            moveTo(row - 1, m_lines.at(row - 1).size());
        return true;
    case tui::Right:
        if (col < size)
            moveTo(row, tui::positionAfter(m_lines.at(row), col));
        else if (row < count - 1)
            moveTo(row + 1, 0);
        return true;
    default:
        break;
    }

    if (m_readOnly)
        return TuiItem::keyEvent(e);

    // Printable character input (0x20+ excludes control bytes 0x01–0x1F).
    if (tui::isCharacter(key) && !e.text.isEmpty()) {
        // Overwrite mode replaces chars under the cursor within the current
        // line (up to its end) instead of shifting them right.
        QString& line = m_lines[row];
        const int end = m_overwriteMode ? tui::overwriteEnd(line, col, e.text) : col;
        line.replace(col, end - col, e.text);
        edited(count, row, col + e.text.length());
        return true;
    }

    switch (key) {
    case tui::Insert:
        setOverwriteMode(!m_overwriteMode);
        return true;
    case tui::Tab:
        m_lines[row].insert(col, QStringLiteral("    "));
        edited(count, row, col + 4);
        return true;
    case tui::Enter: {
        const QString tail = m_lines.at(row).mid(col);
        m_lines[row].truncate(col);
        m_lines.insert(row + 1, tail);
        edited(count, row + 1, 0);
        return true;
    }
    case tui::Backspace:
        if (col > 0) {
            const int before = tui::positionBefore(m_lines.at(row), col);
            m_lines[row].remove(before, col - before);
            edited(count, row, before);
        } else if (row > 0) {
            const int joint = m_lines.at(row - 1).size();
            m_lines[row - 1] += m_lines.takeAt(row);
            edited(count, row - 1, joint);
        }
        return true;
    case tui::Delete:
        if (col < size) {
            m_lines[row].remove(col, tui::positionAfter(m_lines.at(row), col) - col);
            edited(count, row, col);
        } else if (row < count - 1) {
            m_lines[row] += m_lines.takeAt(row + 1);
            edited(count, row, col);
        }
        return true;
    default:
        break;
    }

    return TuiItem::keyEvent(e);
}
