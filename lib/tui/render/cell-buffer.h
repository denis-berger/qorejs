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

// 0xRRGGBB color. The high byte being non-zero marks "no color set" so the
// emitter falls back to SGR 39/49 (terminal default fg/bg). Picked instead
// of a separate has_fg/has_bg bool to keep Cell pack-friendly.
constexpr uint32_t ColorDefault = 0xFF000000u;

struct Cell {
    uint32_t ch    = ' ';
    uint32_t fg    = ColorDefault;
    uint32_t bg    = ColorDefault;
    uint8_t  attrs = 0;

    bool operator==(const Cell&) const = default;
};

// ch == 0 marks the right half of a wide-char (continuation). The emitter
// skips these cells; their fg/bg/attrs mirror the leading cell so style
// runs coalesce correctly across wide chars.
constexpr uint32_t kWideContinuation = 0;

// The six characters drawn for a box border.  Default is the single-line set
// (┌┐└┘─│); a glyph theme swaps in double/rounded/thick/ascii/none via
// tui::borderGlyphs() (tui-glyphs.h).  All forms are 1 cell wide so
// the border footprint is identical regardless of preset.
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
    // OR the dim attribute into every cell — used to shade the background
    // behind a modal overlay.
    void applyDim();
    void swap(CellBuffer& other) noexcept;
    // Half a wide character becomes a space. What is painted over one half leaves
    // the other behind; sent like that, it would move the rest of its line.
    void mendWide();

    const Cell& cellAt(int col, int row) const;
    void        setCell(int col, int row, const Cell& c);

    // Write `text` starting at (col, row). Honors wide chars (sets the
    // continuation cell to ch=0). Stops at min(m_cols, maxCol). A wide
    // char that would straddle the clip boundary is skipped entirely so
    // the continuation sentinel is never missing. Returns the next free column.
    int putString(int col, int row, const QString& text,
                  uint32_t fg = ColorDefault,
                  uint32_t bg = ColorDefault,
                  uint8_t  attrs = 0,
                  int      maxCol = std::numeric_limits<int>::max(),
                  int      minCol = std::numeric_limits<int>::min());

    // Copy a rectangular region from `src` into this buffer. Cells outside
    // either buffer's bounds are silently skipped. Wide characters clipped
    // at the left or right edge of the region are replaced with spaces.
    void blit(const CellBuffer& src,
              int srcX, int srcY,
              int dstX, int dstY,
              int w, int h);

    // Draw a box-drawing border around (x, y, w, h). Title is centered on
    // the top edge. Does nothing if w < 2 or h < 2.  attrs are applied to
    // every border cell (e.g. AttrDim for subtle borders).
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
