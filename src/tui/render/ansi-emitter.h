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

// Read $NO_COLOR / $COLORTERM / $TERM to pick the best palette. Called once
// at Screen/InlineRegion construction; the result is then cached.
ColorTier detectColorTier();

// Full redraw: home the cursor at the start of each row, walk every cell,
// coalesce same-style runs, emit a trailing SGR-reset. Cell::ch == 0
// (wide continuation) is skipped — its half was emitted as part of the
// wide leader.
void emitFull(const CellBuffer& buf, ColorTier tier, QByteArray& out,
              int startRow = 1);

// Diff redraw: compare oldBuf and newBuf cell-by-cell, emit only the
// changed cells with cursor moves and SGR transitions. Falls back to a
// full redraw when the two buffers have different dimensions.
void emitDiff(const CellBuffer& oldBuf, const CellBuffer& newBuf,
              ColorTier tier, QByteArray& out, int startRow = 1);

} // namespace tui
