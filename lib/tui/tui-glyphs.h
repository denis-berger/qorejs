#pragma once

#include <QString>

#include "tui/render/cell-buffer.h"  // BorderGlyphs

// The characters widgets are drawn with, by the name of a set. All sets of a role take the same
// number of cells, so another one needs no new layout. Without `unicode` they are ASCII.

namespace tui {

// single (also for an unknown name), double, rounded, thick, ascii, none. `none` is blank in ASCII too.
BorderGlyphs borderGlyphs(const QString& preset, bool unicode);

// One cell each: brackets [ ] (default), angles < >, arrows ❮ ❯, guillemets « ». The last two are
// brackets in ASCII.
QString buttonOpen(const QString& preset, bool unicode);
QString buttonClose(const QString& preset, bool unicode);

// Three cells: brackets [✓] [ ] (default), boxes [■] [ ], parens (•) ( ). In ASCII with an x in it.
QString toggleOn(const QString& preset, bool unicode);
QString toggleOff(const QString& preset, bool unicode);

// half-block ▐ (default), full-block █, pipe |, which is the one for ASCII.
uint32_t scrollbarThumb(const QString& preset, bool unicode);

// A cell filled from the left: 0 is a space, 1 to 7 are ▏▎▍▌▋▊▉, 8 is █.
uint32_t leftBlock(int eighths);

// chevron > (default, and for ASCII), arrow →, star *.
QString marker(const QString& preset, bool unicode);

// By $LC_ALL, $LC_CTYPE and $LANG.
bool detectUnicodeFromEnv();

} // namespace tui
