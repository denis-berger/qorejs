#pragma once

// Lightweight value types shared by TuiTheme (the palette) and TuiItem (the
// resolver) without dragging the QML element header into tui-item.h.  Kept
// host-agnostic: no QObject, no QtQml.

namespace tui {

// A theme role: the semantic slot a widget reads while drawing (see
// plans/done/007-tui-themes-styles.md "Tier 3").  The enum order is the index into
// TuiTheme's per-role storage, so keep `Count` last.
enum class Role {
    Base,       // default fg/bg of content (Label, Button, rows, ...)
    Accent,     // Progress fill, emphasis
    Focus,      // focused-widget highlight (replaces universal AttrReverse)
    Selection,  // List/Table selected row
    Header,     // Table header row (replaces hardcoded AttrBold)
    Muted,      // placeholder, empty track, scrollbar thumb (AttrDim)
    Border,     // item borders
    Count
};

// The "Style triple": fg/bg are 0xRRGGBB, -1 = unset (cascade keeps walking /
// terminal default); attrs is a CellAttr bitfield (merged, never -1).
struct Style {
    int fg    = -1;
    int bg    = -1;
    int attrs = 0;
};

// A glyph role: the chrome character set a widget reads while drawing (the
// glyph sibling of Role; see plans/done/007-tui-themes-styles.md "Glyph layer").  Each
// role is selected on a Theme by a preset NAME (an empty name = unset, cascade
// keeps walking).  Resolution preserves the column footprint, so a glyph swap
// is repaint-only (never relayout) — unlike a Skin change.
enum class Glyph {
    Border,     // 6 box-drawing chars (corners + horizontal + vertical)
    Button,     // left/right delimiters around a Button label
    Toggle,     // on/off indicator strings (Checkbox)
    Scrollbar,  // ScrollView thumb char
    Marker,     // List selection prefix char
    Count
};

} // namespace tui
