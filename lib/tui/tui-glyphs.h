#pragma once

#include <QString>

#include "tui/render/cell-buffer.h"  // BorderGlyphs

// The glyph layer of the TUI theming model (sibling of the color palette; see
// plans/done/007-tui-themes-styles.md "Glyph layer").  Pure functions mapping a preset
// NAME + the resolved `unicode` flag to concrete chrome characters.  Every
// preset preserves the column footprint of its role, so a glyph swap is
// repaint-only (no relayout).  When `unicode` is false the ASCII fallback form
// of the preset is returned (the glyph analog of color-tier downsampling).
//
// Host-agnostic: QString + cell_buffer only, no QObject/QtQuick.

namespace tui {

// Border box set.  Presets: single (default), double, rounded, thick, ascii,
// none.  An empty/unknown name resolves to single.  `unicode == false` forces
// the ascii set for any non-ascii preset; `none` (blank) stays blank.
BorderGlyphs borderGlyphs(const QString& preset, bool unicode);

// Button label delimiters (1 cell each).  Presets: brackets [ ] (default),
// angles < >, arrows ❮ ❯, guillemets « ».  `unicode == false` falls back to
// brackets for the non-ascii presets.
QString buttonOpen(const QString& preset, bool unicode);
QString buttonClose(const QString& preset, bool unicode);

// Checkbox on/off indicators (equal width, 3 cells).  Presets: brackets
// [✓]/[ ] (default), boxes [■]/[ ], parens (•)/( ).  `unicode == false`
// substitutes the ascii inner char ([x]/(x)) without changing width.
QString toggleOn(const QString& preset, bool unicode);
QString toggleOff(const QString& preset, bool unicode);

// ScrollView thumb (1 cell).  Presets: half-block ▐ (default), full-block █,
// pipe |.  `unicode == false` falls back to pipe.
uint32_t scrollbarThumb(const QString& preset, bool unicode);

// Sub-cell horizontal fill: an `eighths`-of-a-cell left-fill block (used by
// Progress for finer-than-one-cell precision).  0 → space, 1..7 → ▏▎▍▌▋▊▉,
// 8 → █ (full block).  Out-of-range clamps to the ends.
uint32_t leftBlock(int eighths);

// List selection marker (1 cell).  Presets: chevron > (default), arrow →,
// star *.  `unicode == false` falls back to chevron for the non-ascii arrow.
QString marker(const QString& preset, bool unicode);

// Whether the locale advertises a UTF-8 capable terminal ($LC_ALL / $LC_CTYPE
// / $LANG contains "UTF-8"/"utf8").  The default for Theme.unicode when unset.
bool detectUnicodeFromEnv();

} // namespace tui
