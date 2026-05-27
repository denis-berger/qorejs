#include "cell_buffer.h"

#include "unicode_width.h"

#include <utility>

namespace tui {

void CellBuffer::resize(int cols, int rows) {
    m_cols = cols < 0 ? 0 : cols;
    m_rows = rows < 0 ? 0 : rows;
    m_cells.fill(Cell{}, m_cols * m_rows);
}

void CellBuffer::fill(const Cell& c) {
    for (Cell& cell : m_cells) cell = c;
}

void CellBuffer::swap(CellBuffer& other) noexcept {
    std::swap(m_cols, other.m_cols);
    std::swap(m_rows, other.m_rows);
    m_cells.swap(other.m_cells);
}

const Cell& CellBuffer::cellAt(int col, int row) const {
    static const Cell kEmpty{};
    if (col < 0 || col >= m_cols || row < 0 || row >= m_rows) return kEmpty;
    return m_cells[row * m_cols + col];
}

void CellBuffer::setCell(int col, int row, const Cell& c) {
    if (col < 0 || col >= m_cols || row < 0 || row >= m_rows) return;
    m_cells[row * m_cols + col] = c;
}

int CellBuffer::putString(int col, int row, const QString& text,
                          uint32_t fg, uint32_t bg, uint8_t attrs, int maxCol) {
    if (row < 0 || row >= m_rows) return col;
    // Effective right clip: honour both the buffer edge and the optional cap.
    const int clipCol = (maxCol >= 0 && maxCol < m_cols) ? maxCol : m_cols;
    QVector<uint32_t> cps = ucs4FromQString(text);
    for (uint32_t cp : cps) {
        if (col >= clipCol) break;
        int w = charWidth(cp);
        if (w < 0) {            // control codepoint
            w  = 1;
            cp = uint32_t('?');
        }
        if (w == 0) continue;   // combining: simplification, skip (m2)

        if (col < 0) { col += w; continue; }

        // Skip a wide char that would straddle the clip boundary — writing
        // the leader without the continuation leaves the buffer in an
        // inconsistent state that the emitter cannot recover from.
        if (w == 2 && col + 1 >= clipCol) { col += w; continue; }

        Cell& cell = m_cells[row * m_cols + col];
        cell.ch    = cp;
        cell.fg    = fg;
        cell.bg    = bg;
        cell.attrs = attrs;

        if (w == 2) {
            Cell& next = m_cells[row * m_cols + col + 1];
            next.ch    = kWideContinuation;
            next.fg    = fg;
            next.bg    = bg;
            next.attrs = attrs;
        }
        col += w;
    }
    return col;
}

void CellBuffer::blit(const CellBuffer& src,
                      int srcX, int srcY,
                      int dstX, int dstY,
                      int w, int h) {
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

} // namespace tui
