#include "cell-buffer.h"

#include "unicode-width.h"

#include <utility>

namespace tui {

// -----------------------------------------------------------------------------

void CellBuffer::resize(int cols, int rows)
{
    m_cols = cols < 0 ? 0 : cols;
    m_rows = rows < 0 ? 0 : rows;
    m_cells.fill(Cell{}, at(0, m_rows));
}

// -----------------------------------------------------------------------------

void CellBuffer::fill(const Cell& c)
{
    for (Cell& cell : m_cells)
        cell = c;
}

// -----------------------------------------------------------------------------

void CellBuffer::applyDim()
{
    for (Cell& cell : m_cells)
        cell.attrs |= AttrDim;
}

// -----------------------------------------------------------------------------

void CellBuffer::swap(CellBuffer& other) noexcept
{
    std::swap(m_cols, other.m_cols);
    std::swap(m_rows, other.m_rows);
    std::swap(m_originCol, other.m_originCol);
    std::swap(m_originRow, other.m_originRow);
    m_cells.swap(other.m_cells);
}

// -----------------------------------------------------------------------------

void CellBuffer::mendWide()
{
    for (int r = 0; r < m_rows; ++r) {
        bool leader = false;                       // the cell before is a wide one
        for (int c = 0; c < m_cols; ++c) {
            Cell& cell = m_cells[at(c, r)];
            if (cell.ch == kWideContinuation) {
                if (!leader)
                    cell.ch = ' ';
                leader = false;
                continue;
            }
            leader = cell.ch >= 0x1100 && charWidth(cell.ch) == 2;
            if (leader && (c + 1 >= m_cols || m_cells[at(c + 1, r)].ch != kWideContinuation)) {
                cell.ch = ' ';
                leader  = false;
            }
        }
    }
}

// -----------------------------------------------------------------------------

const Cell& CellBuffer::cellAt(int col, int row) const
{
    static const Cell kEmpty{};
    col -= m_originCol;
    row -= m_originRow;
    if (col < 0 || col >= m_cols || row < 0 || row >= m_rows)
        return kEmpty;
    return m_cells[at(col, row)];
}

// -----------------------------------------------------------------------------

void CellBuffer::setCell(int col, int row, const Cell& c)
{
    col -= m_originCol;
    row -= m_originRow;
    if (col < 0 || col >= m_cols || row < 0 || row >= m_rows)
        return;
    m_cells[at(col, row)] = c;
}

// -----------------------------------------------------------------------------

int CellBuffer::putString(int col, int row, const QString& text,
                          uint32_t fg, uint32_t bg, uint8_t attrs, int maxCol,
                          int minCol)
{
    row -= m_originRow;
    if (row < 0 || row >= m_rows)
        return col;
    // Effective clip: honour both the buffer edges and the optional caps.
    const int clipCol = qMin(m_originCol + m_cols, maxCol);
    const int firstCol = qMax(m_originCol, minCol);
    QVector<uint32_t> cps = ucs4FromQString(text);
    for (uint32_t cp : cps) {
        if (col >= clipCol)
            break;
        int w = charWidth(cp);
        if (w < 0) {            // control codepoint
            w  = 1;
            cp = uint32_t('?');
        }
        if (w == 0)
            continue;   // combining: simplification, skip (m2)

        if (col < firstCol) {   // half of a wide one that is cut stays blank
            col += w;
            continue;
        }

        // Skip a wide char that would straddle the clip boundary — writing
        // the leader without the continuation leaves the buffer in an
        // inconsistent state that the emitter cannot recover from.
        if (w == 2 && col + 1 >= clipCol) {
            col += w;
            continue;
        }

        Cell& cell = m_cells[at(col - m_originCol, row)];
        cell.ch    = cp;
        cell.fg    = fg;
        cell.bg    = bg;
        cell.attrs = attrs;

        if (w == 2) {
            Cell& next = m_cells[at(col - m_originCol + 1, row)];
            next.ch    = kWideContinuation;
            next.fg    = fg;
            next.bg    = bg;
            next.attrs = attrs;
        }
        col += w;
    }
    return col;
}

// -----------------------------------------------------------------------------

void CellBuffer::blit(const CellBuffer& src,
                      int srcX, int srcY,
                      int dstX, int dstY,
                      int w, int h)
{
    for (int r = 0; r < h; ++r) {
        for (int c = 0; c < w; ++c) {
            Cell cell = src.cellAt(srcX + c, srcY + r);
            // Left edge: orphaned wide-char continuation without its leader.
            if (c == 0 && cell.ch == kWideContinuation)
                cell.ch = ' ';
            // Right edge: wide leader whose continuation falls outside the region.
            if (c == w - 1 && cell.ch != kWideContinuation) {
                int cw = charWidth(cell.ch);
                if (cw == 2)
                    cell.ch = ' ';
            }
            setCell(dstX + c, dstY + r, cell);
        }
    }
}

// -----------------------------------------------------------------------------

void CellBuffer::drawBorder(int x, int y, int w, int h,
                            uint32_t fg, uint32_t bg,
                            const QString& title, uint8_t attrs,
                            const BorderGlyphs& g)
{
    if (w < 2 || h < 2)
        return;

    // Corners
    setCell(x,         y,         {g.tl, fg, bg, attrs});
    setCell(x + w - 1, y,         {g.tr, fg, bg, attrs});
    setCell(x,         y + h - 1, {g.bl, fg, bg, attrs});
    setCell(x + w - 1, y + h - 1, {g.br, fg, bg, attrs});

    // Only as far as it is seen: the box may be of any size.
    const QRect view = window();

    // Top and bottom edge
    for (int c = qMax(x + 1, view.x()); c < qMin(x + w - 1, view.x() + view.width()); ++c) {
        setCell(c, y,         {g.h, fg, bg, attrs});
        setCell(c, y + h - 1, {g.h, fg, bg, attrs});
    }

    // Left and right edges
    for (int r = qMax(y + 1, view.y()); r < qMin(y + h - 1, view.y() + view.height()); ++r) {
        setCell(x,         r, {g.v, fg, bg, attrs});
        setCell(x + w - 1, r, {g.v, fg, bg, attrs});
    }

    // Title: centered on the top edge, overwriting ─ chars.
    if (!title.isEmpty()) {
        const int titleWidth = textWidth(title);
        int innerW = w - 2; // space between corners
        if (titleWidth > innerW)
            return; // doesn't fit
        int startC = x + 1 + (innerW - titleWidth) / 2;
        putString(startC, y, title, fg, bg, 0, x + w - 1);
    }
}

} // namespace tui
