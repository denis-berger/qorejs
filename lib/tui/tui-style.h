#pragma once

// The types of the theme, without its QML element.

namespace tui {

// What a widget asks a theme for. An index too: Count stays the last one.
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

// Colors are 0xRRGGBB, -1 is unset. attrs is of tui::CellAttr and never unset.
struct Style {
    int fg    = -1;
    int bg    = -1;
    int attrs = 0;
};

// The same for the characters: a theme names a set for each (tui-glyphs.h).
enum class Glyph {
    Border,     // 6 box-drawing chars (corners + horizontal + vertical)
    Button,     // left/right delimiters around a Button label
    Toggle,     // on/off indicator strings (Checkbox)
    Scrollbar,  // ScrollView thumb char
    Marker,     // List selection prefix char
    Count
};

} // namespace tui
