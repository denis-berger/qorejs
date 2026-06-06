#pragma once

// Lightweight value types shared by TuiTheme (the palette) and TuiItem (the
// resolver) without dragging the QML element header into tui_item.h.  Kept
// host-agnostic: no QObject, no QtQml.

namespace tui {

// A theme role: the semantic slot a widget reads while drawing (see
// plans/tui-themes-styles.md "Tier 3").  The enum order is the index into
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

} // namespace tui
