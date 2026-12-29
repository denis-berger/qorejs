#pragma once

#include <QRect>
#include <QString>
#include <QVector>
#include <cstdint>
#include <limits>

namespace tui {

enum CellAttr : uint8_t {
    AttrBold      = 1u << 0,
    AttrDim       = 1u << 1,
    AttrItalic    = 1u << 2,
    AttrUnderline = 1u << 3,
    AttrReverse   = 1u << 4,
};

// 0xRRGGBB. A high byte that is not 0 means no color: that of the terminal.
constexpr uint32_t ColorDefault = 0xFF000000u;

struct Cell {
    uint32_t ch    = ' ';
    uint32_t fg    = ColorDefault;
    uint32_t bg    = ColorDefault;
    uint8_t  attrs = 0;

    bool operator==(const Cell&) const = default;
};

// The `ch` of the right half of a wide character. It is not sent. Its colors are those of the left
// half, so that a run of one style goes on over it.
constexpr uint32_t kWideContinuation = 0;

// What a border is drawn with: single lines by default, others by the theme (tui::borderGlyphs()).
// All of them take one cell.
struct BorderGlyphs {
    uint32_t tl = U'┌', tr = U'┐', bl = U'└', br = U'┘';
    uint32_t h  = U'─', v  = U'│';
};

class CellBuffer {
public:
    CellBuffer() = default;
    CellBuffer(int cols, int rows) { resize(cols, rows); }

    void resize(int cols, int rows);
    int  cols() const { return m_cols; }
    int  rows() const { return m_rows; }

    // Make it a window on a larger surface, with its first cell at (col, row) there:
    // all positions are those of the surface then, and what is beside the window is
    // not drawn.
    void  setOrigin(int col, int row) { m_originCol = col; m_originRow = row; }
    QRect window() const { return QRect(m_originCol, m_originRow, m_cols, m_rows); }

    void fill(const Cell& c);
    void clear() { fill(Cell{}); }
    // For what is behind a modal overlay.
    void applyDim();
    void swap(CellBuffer& other) noexcept;
    // Half a wide character becomes a space. What is painted over one half leaves
    // the other behind; sent like that, it would move the rest of its line.
    void mendWide();

    const Cell& cellAt(int col, int row) const;
    void        setCell(int col, int row, const Cell& c);

    // Writes `text` from (col, row) on, up to maxCol. A wide character that would not fit there is
    // left out. Returns the next free column.
    int putString(int col, int row, const QString& text,
                  uint32_t fg = ColorDefault,
                  uint32_t bg = ColorDefault,
                  uint8_t  attrs = 0,
                  int      maxCol = std::numeric_limits<int>::max(),
                  int      minCol = std::numeric_limits<int>::min());

    // Copies a part of `src`, as far as both have it. Half a wide character at an edge becomes a space.
    void blit(const CellBuffer& src,
              int srcX, int srcY,
              int dstX, int dstY,
              int w, int h);

    // The title is in the middle of the top edge. Nothing if w < 2 or h < 2.
    void drawBorder(int x, int y, int w, int h,
                    uint32_t fg = ColorDefault, uint32_t bg = ColorDefault,
                    const QString& title = {}, uint8_t attrs = 0,
                    const BorderGlyphs& glyphs = {});

private:
    // In qsizetype: columns times rows can be more than an int holds.
    qsizetype at(int col, int row) const { return qsizetype(row) * m_cols + col; }

    int           m_cols = 0;
    int           m_rows = 0;
    int           m_originCol = 0;
    int           m_originRow = 0;
    QVector<Cell> m_cells;
};

} // namespace tui
