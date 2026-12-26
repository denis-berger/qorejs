# TUI Theming

The `Tui` module ships a **theme** layer: a palette of semantic *roles*
(colors + text attributes) that widgets read while they draw, instead of
hard-coding colors per instance. A theme is scoped to a subtree, so different
parts of one screen can look different, and a whole app can be restyled by
swapping a single palette.

> Works in any QML host that `import Tui` (`qorejs`, `qoreml`, `qml`).

## Quick start

```qml
import QtQml
import Tui

Screen {
    // One palette for the whole screen.
    theme: Theme { name: "nord" }

    Vbox {
        Label    { text: "Themed by role" }
        Button   { text: "Focus me"; focus: true }
        Progress { value: 0.6; showPercent: true; Tui.fillWidth: true }
    }
}
```

Every widget under the `Screen` now resolves its colors from the `nord`
palette. Apps that set **no** theme render exactly as before (terminal
defaults) — theming is purely additive.

## Roles

A theme defines up to seven roles. Each role is a **Style**: `{ fg, bg, attrs }`.
`fg`/`bg` are `0xRRGGBB` integers (or `-1` = unset → inherit/terminal default);
`attrs` is a bitfield of `Tui.Attr` values.

| Role | Drives |
|------|--------|
| `base`      | default fg/bg of content — Label, Button, Checkbox, Input, TextEdit, Spinner, List/Table rows |
| `accent`    | Progress fill, Spinner |
| `focus`     | the focused widget's highlight (replaces the default reverse-video) |
| `selection` | the selected row in a List / Table |
| `header`    | the Table header row (replaces the default bold) |
| `muted`     | Input placeholder, Progress empty track, ScrollView scrollbar |
| `border`    | item borders (`border: true`) |

```qml
Theme {
    base:      { fg: 0xd8dee9, bg: 0x2e3440 }
    accent:    { fg: 0x88c0d0 }
    focus:     { bg: 0x434c5e }                 // a bg highlight instead of reverse
    selection: { fg: 0xeceff4, bg: 0x5e81ac }
    header:    { fg: 0x88c0d0, attrs: Tui.Attr.Bold }
    muted:     { fg: 0x4c566a, attrs: Tui.Attr.Dim }
    border:    { fg: 0x4c566a }
}
```

Assign each role **whole** (a complete JS map). Omitted fields default to unset.

### `Tui.Attr`

A singleton mirroring the cell attribute bits, OR them together:

```
Tui.Attr.None  Tui.Attr.Bold  Tui.Attr.Dim
Tui.Attr.Italic  Tui.Attr.Underline  Tui.Attr.Reverse
```

```qml
header: { fg: 0xffffff, attrs: Tui.Attr.Bold | Tui.Attr.Underline }
```

## Built-in palettes

Set `name` to pre-load a complete palette:

```qml
theme: Theme { name: "dracula" }
```

Available: `dark`, `light`, `nord`, `dracula`, `gruvbox`, `catppuccin`.

You can override individual roles on top of a built-in (per field):

```qml
theme: Theme {
    name: "nord"
    accent: { fg: 0xffcc00 }   // keep nord, but recolor the accent
}
```

## Glyphs

A theme also carries a **glyph** layer: the box-drawing and chrome characters
widgets use, as a sibling of the color roles. Same cascade, same `name` /
`inherit` / `changed()` mechanics — a built-in palette ships both its colors
*and* its glyph choices; you override per role.

Each glyph role is a **preset name** (a string). Every preset in a role is
width-preserving (1 cell in → 1 cell out), so swapping one is repaint-only and
never reflows layout.

| Role | Property | Presets (first = default) |
|------|----------|---------------------------|
| border    | `borderStyle`    | `single`, `double`, `rounded`, `thick`, `ascii`, `none` |
| button    | `buttonStyle`    | `brackets` `[ ]`, `angles` `< >`, `arrows` `❮ ❯`, `guillemets` `« »` |
| toggle    | `toggleStyle`    | `brackets` `[✓]`/`[ ]`, `parens` `(•)`/`( )`, `boxes` `[■]`/`[ ]` |
| scrollbar | `scrollbarStyle` | `half-block` `▐`, `full-block` `█`, `pipe` `\|` |
| marker    | `markerStyle`    | `chevron` `>`, `arrow` `→`, `star` `*` |

```qml
theme: Theme {
    name: "nord"
    borderStyle: "rounded"
    buttonStyle: "angles"
    markerStyle: "arrow"
}
```

The `marker` preset only applies to a `List` that has **not** set an explicit
`prefix` (an explicit prefix always wins).

### `unicode` — ASCII fallback

`Theme.unicode` is tri-state:

- **unset** (default) — cascade to an ancestor theme, else auto-detect from
  `$LANG`/`$LC_ALL` (UTF-8 locale → Unicode glyphs, otherwise ASCII).
- **`true`** — force Unicode presets.
- **`false`** — force the ASCII fallback for every glyph role, regardless of the
  palette (`double`/`rounded`/`thick` borders collapse to `+`/`-`/`|`, `❮ ❯`
  buttons to `< >`, `▐` thumb to `|`, etc.).

It is independent of color depth — you can run truecolor colors with ASCII
glyphs on a capable terminal that lacks a Unicode locale:

```qml
theme: Theme { name: "dracula"; unicode: false }
```

Spinner frame sets (`style: Spinner.Dots`…) and Progress `filledChar`/`emptyChar` are
**per-instance properties**, not glyph roles — they're widget content, not
theme chrome.

## Per-subtree scoping

Any item can carry its own `theme:`. Resolution walks **up** the item tree and
the nearest themed ancestor wins — so a panel can look different from the rest
of the screen:

```qml
Screen {
    theme: Theme { name: "gruvbox" }   // app default

    Hbox {
        Vbox { /* inherits gruvbox */
            Label { text: "main" }
        }
        Vbox {
            theme: Theme { name: "nord" }   // this panel only
            Label { text: "side panel" }
        }
    }
}
```

This is the mechanism the live-editor example uses to theme its **preview**
without touching the editor chrome — see `examples/tui/live-editor/`
(Ctrl+T cycles the preview palette).

## Resolution order

For each widget, per role, at paint time:

1. An **explicit per-widget property** wins — e.g. a `Label { fg: 0xff0000 }`
   or a Table's `selectedBg`. (Set to `-1`/unset to defer to the theme.)
2. Otherwise the **nearest themed ancestor** that defines the field, walking up
   the tree.
3. Otherwise the **terminal default**.

Text attributes (`attrs`) are *merged* (OR-ed) down the chain rather than
replaced.

### Isolation: `inherit`

By default a theme **cascades**: a role/field it leaves unset keeps walking up
to an ancestor theme. Set `inherit: false` to make a theme *hermetic* — unset
roles fall straight to the terminal default and never consult an ancestor.
Useful for a preview pane that must not be tinted by the host app:

```qml
Item {
    theme: Theme { inherit: false }   // a clean slate, ignores outer themes
    // ...
}
```

## Runtime swaps

Reassigning `name` (or any role) repaints the affected subtree live:

```qml
Screen {
    id: root
    property var names: ["dark", "nord", "dracula"]
    property int i: 0
    theme: Theme { name: root.names[root.i] }

    onKeyPressed: function(key, text) {
        if (text === "t") root.i = (root.i + 1) % root.names.length
    }
}
```

## Notes

- **Color depth.** Themes use 24-bit `0xRRGGBB`. On a truecolor terminal
  (`COLORTERM=truecolor`) colors are emitted exactly; on 256- or 16-color
  terminals the emitter downsamples to the nearest available color. With 16 colors a
  dark gray is number 8, "bright black", so that it can be read on black.
- **No-theme parity.** With no theme in scope every role is unset, so output is
  byte-identical to a pre-theming app. Adding a theme never changes layout, only
  colors/attributes.
- **Glyphs vs colors.** A theme carries both: color/attribute *roles* (this
  page's first half) and glyph *presets* (the [Glyphs](#glyphs) section). They
  share one cascade. For swapping how a whole *widget* draws — not just its
  colors and chrome chars — see [Skins](12-skins.md).
- See also: `examples/tui/tui-theme.qml` (live palette swap + scoped subtree),
  `examples/tui/tui-glyphs.qml` (glyph presets + ASCII fallback), and the design
  notes in `plans/done/007-tui-themes-styles.md`.
