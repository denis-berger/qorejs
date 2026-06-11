# TUI Widgets

A reference for the visual widgets in the `Tui` module. Every widget is an
`Item`, so it also carries the base properties — `x`/`y`/`width`/`height`,
`visible`, `focus`/`activeFocus`, `border`/`borderTitle`/`borderFg`/`borderBg`,
the `Tui.*` [layout](02-layout.md) attached properties, and `theme`/`skin`.

> `fg`/`bg` are `0xRRGGBB` integers, or `-1`/unset to defer to the
> [theme](11-theming.md) / terminal default.

## Label

Static (or bound) text. Self-sizes to its content.

| Property | Type | |
|----------|------|---|
| `text` | string | the displayed text |
| `fg` / `bg` | int | colors |

```qml
Label { text: "Ready"; fg: 0x00ff00 }
```

## Button

A focusable, clickable label.

| Member | Type | |
|--------|------|---|
| `text` | string | label |
| `fg` / `bg` | int | colors |
| `clicked()` | signal | fired on `Enter`/`Space` (when focused) or mouse press |

```qml
Button { text: "Save"; focus: true; onClicked: save() }
```

## Checkbox

A toggle. Toggles on `Space`/`Enter` **and** mouse press, emitting `toggled`
either way.

| Member | Type | |
|--------|------|---|
| `text` | string | label beside the box |
| `checked` | bool | state |
| `fg` / `bg` | int | colors |
| `toggled()` | signal | state changed |

```qml
Checkbox { text: "Enable logging"; checked: true; onToggled: apply(checked) }
```

## Input

A single-line text field. See [Text input](06-text-input.md) for cursor and
editing detail.

| Member | Type | |
|--------|------|---|
| `text` | string | content (read/write) |
| `placeholderText` | string | shown (muted) when empty |
| `maximumLength` | int | max chars (0 = unlimited) |
| `cursorPosition` | int | caret index |
| `overwriteMode` | bool | replace instead of insert (toggled by `Insert`) |
| `fg` / `bg` | int | colors |
| `accepted()` | signal | `Enter` pressed |

```qml
Input { placeholderText: "search…"; focus: true; onAccepted: run(text) }
```

## TextEdit

Multi-line editor. Tab inserts 4 spaces (it claims `Tab`, so focus leaves only
via arrows/click). See [Text input](06-text-input.md).

| Member | Type | |
|--------|------|---|
| `text` | string | full content |
| `lineCount` | int | read-only |
| `cursorRow` / `cursorCol` | int | caret position in **characters** (read-only) |
| `readOnly` | bool | disable editing |
| `overwriteMode` | bool | replace vs insert |
| `fg` / `bg` | int | colors |

```qml
TextEdit { Tui.fillWidth: true; Tui.fillHeight: true; text: fileContents }
```

## List

Single-select string list with keyboard navigation and scrolling.

| Member | Type | |
|--------|------|---|
| `model` | string[] | the rows |
| `currentIndex` | int | selected row |
| `currentItem` | string | selected text (read-only) |
| `count` | int | read-only |
| `prefix` | string | marker drawn before the current row (else the theme's marker glyph) |
| `fg` / `bg` / `selectedFg` / `selectedBg` | int | colors |
| `accepted()` | signal | `Enter` on the current row |

```qml
List {
    model: ["one", "two", "three"]
    focus: true
    onAccepted: console.log(currentItem)
}
```

## Table

Multi-column data display.

| Member | Type | |
|--------|------|---|
| `columns` | list of `{ header, width, key }` | column definitions |
| `model` | list of maps | one map per row, keyed by column `key` |
| `currentIndex` | int | selected row |
| `currentItem` | map | selected row (read-only) |
| `count` | int | read-only |
| `showHeader` | bool | draw the header row |
| `separator` | string | inter-column separator |
| `fg`/`bg`/`selectedFg`/`selectedBg`/`headerFg`/`headerBg` | int | colors |
| `accepted()` | signal | `Enter` on the current row |

```qml
Table {
    columns: [ { header: "Name", width: 12, key: "name" },
               { header: "Size", width: 8,  key: "size" } ]
    model: [ { name: "a.txt", size: "1k" }, { name: "b.txt", size: "4k" } ]
    focus: true
}
```

## Progress

A horizontal bar, `value` in `0..1`.

| Member | Type | |
|--------|------|---|
| `value` | real | 0.0–1.0 |
| `filledChar` / `emptyChar` | string | track glyphs (per-instance, not theme) |
| `showPercent` | bool | append `NN%` |
| `fg` / `bg` | int | colors (fill = `accent` role, track = `muted`) |

```qml
Progress { value: 0.42; showPercent: true; Tui.fillWidth: true }
```

**Sub-cell precision.** With the default block fill (`█`) on a unicode terminal,
the bar advances at **eighth-of-a-cell** granularity: the boundary cell renders a
partial left block (`▏▎▍▌▋▊▉`), so a 10-cell bar shows 80 distinct steps instead
of 10. This is automatic — it needs no property. It falls back to whole-cell
rendering when the terminal is non-unicode (`Theme { unicode: false }`, or a
non-UTF-8 locale) or when `filledChar` is set to a custom glyph.

## Spinner

An animated activity indicator.

| Member | Type | |
|--------|------|---|
| `running` | bool | animate |
| `style` | enum | `Spinner.Dots` (default), `Spinner.Line`, `Spinner.Box`, `Spinner.Star` |
| `interval` | int | ms per frame |
| `fg` / `bg` | int | colors |

```qml
Spinner { running: true; style: Spinner.Dots }
```

## Repeater

Instantiates a `delegate` once per `model` item (an integer count), appending
the instances to the surrounding container. The delegate sees `index`.

```qml
Vbox {
    Repeater {
        model: 5
        delegate: Label { text: "row " + index }
    }
}
```

`model` is an **integer count** — unlike QtQuick's `Repeater` it does not take a
list/array model; the delegate distinguishes instances by `index`. For a
data-driven list with selection/scrolling, prefer `List`/`Table`; `Repeater` is
for static fan-out into a layout.

## Containers and overlays

`ScrollView`, `Canvas`, and `Viewport` are covered in
[Scrolling & clipping](07-scrolling-and-clipping.md); `Popup` in
[Overlays](08-overlays.md).

## Notes

- **Theming.** Each widget resolves [theme roles](11-theming.md) when `fg`/`bg`
  are left unset, so one palette restyles them all. Explicit `fg`/`bg` always
  win.
- **Both skins.** Every visual widget exists as a fast C++ type *and* a pure-QML
  twin (the default [skin](12-skins.md)); they render identically.
- See also: `examples/tui/tui-gallery.qml` exercises the full set on one screen.
