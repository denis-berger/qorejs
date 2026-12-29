#pragma once

#include "cell-buffer.h"

#include <QByteArray>

namespace tui {

enum class ColorTier {
    Mono,       // NO_COLOR: emit attrs only, no color SGR
    Ansi16,     // 30-37 / 90-97
    Ansi256,    // ESC[38;5;Nm
    Truecolor,  // ESC[38;2;R;G;Bm
};

// By $NO_COLOR, $COLORTERM and $TERM.
ColorTier detectColorTier();

// All cells, row by row. The right half of a wide character (Cell::ch == 0) went out with the left one.
void emitFull(const CellBuffer& buf, ColorTier tier, QByteArray& out,
              int startRow = 1);

// Only the cells that differ. All of them if the buffers have different sizes.
void emitDiff(const CellBuffer& oldBuf, const CellBuffer& newBuf,
              ColorTier tier, QByteArray& out, int startRow = 1);

} // namespace tui
