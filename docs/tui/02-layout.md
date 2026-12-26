# TUI Layout

`Tui` lays out its widget tree with **Yoga**, Facebook's flexbox engine — the
same box model as CSS flexbox and QtQuick's `RowLayout`/`ColumnLayout`. You
arrange widgets with containers (`Vbox`/`Hbox`/`Grid`) and tune each child with
`Tui.*` attached properties. Coordinates and sizes are in **terminal cells**.

## Containers

| Type | Flow | Key properties |
|------|------|----------------|
| `Vbox` | children stacked top→bottom | `spacing`, `padding`, `justifyContent`, `alignItems` |
| `Hbox` | children left→right | `spacing`, `padding`, `justifyContent`, `alignItems` |
| `Grid` | left→right, wrapping after `columns` | `columns`, `spacing`, `padding` |
| `Stack` | exactly one child visible at a time | `currentIndex`, `count` |

```qml
Vbox {
    padding: 1          // cells of inset on all sides
    spacing: 1          // cells between children

    Label  { text: "Name:" }
    Input  { focus: true }
    Hbox {
        spacing: 2
        Button { text: "OK" }
        Button { text: "Cancel" }
    }
}
```

`spacing` and `padding` are floats (cell units). Any plain `Item` is also a
flex container — it carries the same `flexDirection`/`spacing`/`padding`/
`justifyContent`/`alignItems` properties as the named boxes (`Vbox` is just an
`Item` pre-set to a column). See [Custom widgets](10-custom-widgets.md).

### `justifyContent` / `alignItems` / `flexDirection` / `flexWrap`

These take **named `Tui.*` enum tokens** (the layout vocabulary lives on the
`Tui` element, so `import Tui` brings them in). `justifyContent` distributes
children along the main axis; `alignItems` aligns them on the cross axis;
`flexDirection` picks the main axis; `flexWrap` lets an overflowing row/column
wrap.

| `justifyContent` | `alignItems` | `flexDirection` | `flexWrap` |
|---|---|---|---|
| `Tui.JustifyFlexStart` (default) | `Tui.AlignAuto` | `Tui.Column` (default) | `Tui.NoWrap` (default) |
| `Tui.JustifyCenter` | `Tui.AlignFlexStart` | `Tui.Row` | `Tui.Wrap` |
| `Tui.JustifyFlexEnd` | `Tui.AlignCenter` | `Tui.ColumnReverse` | `Tui.WrapReverse` |
| `Tui.JustifySpaceBetween` | `Tui.AlignFlexEnd` | `Tui.RowReverse` | |
| `Tui.JustifySpaceAround` | `Tui.AlignStretch` (default) | | |
| `Tui.JustifySpaceEvenly` | `Tui.AlignBaseline` | | |
| | `Tui.AlignSpaceBetween` | | |
| | `Tui.AlignSpaceAround` | | |
| | `Tui.AlignSpaceEvenly` | | |

(`Hbox` is a `Vbox` with `flexDirection: Tui.Row` — the named boxes just pre-set
the direction.) These mirror Yoga's `YGJustify`/`YGAlign`/`YGFlexDirection`/
`YGWrap` value-for-value; the enum is type-checked, so an out-of-set token is a
load-time error.

```qml
Vbox {
    Tui.fillWidth: true; Tui.fillHeight: true
    justifyContent: Tui.JustifyCenter   // center on the main (vertical) axis
    alignItems: Tui.AlignCenter         // center on the cross (horizontal) axis
    Label { text: "centered" }
}
```

### Grid

```qml
Grid {
    columns: 3
    spacing: 1
    Repeater { model: 9; delegate: Button { text: index } }
}
```

Items flow left-to-right and wrap to a new row every `columns` items.

### Stack

A content switcher — only the child at `currentIndex` is visible; the rest are
`display:none` in Yoga (they take **no** layout space).

```qml
Stack {
    id: pages
    currentIndex: 0
    Vbox { Label { text: "page 0" } }
    Vbox { Label { text: "page 1" } }
}
// pages.currentIndex = 1
```

Every child is a page, except a `Popup` and a `Repeater` (the items it makes are pages).
`count` is the number of pages. With fewer pages than `currentIndex` the last one is shown.
The keyboard goes with the page: see [Focus](04-focus-and-keyboard.md#giving-focus).

## Sizing a child: `Tui.*` attached properties

Every item can carry `Tui.<prop>` attached properties that feed Yoga. They are
the per-child knobs (the container properties above are per-parent).

| Property | Type | Effect |
|----------|------|--------|
| `Tui.fillWidth` / `fillHeight` | bool | fill the parent in that direction: along its axis the free space is shared (as `flexGrow: 1`), across it the item gets the whole size, also with a `width`/`height` of its own |
| `Tui.preferredWidth` / `preferredHeight` | float | the item's basis size in cells |
| `Tui.minimumWidth` / `minimumHeight` | float | lower clamp |
| `Tui.maximumWidth` / `maximumHeight` | float | upper clamp |
| `Tui.flexGrow` | float | share of free space to absorb (default 0) |
| `Tui.flexShrink` | float | share of overflow to give up (default 0: a child keeps its size and is cut) |
| `Tui.alignSelf` | `Tui.Align*` | override the parent's `alignItems` for this child |
| `Tui.margins` | float | outer space on all four sides |
| `Tui.leftMargin` / `topMargin` / `rightMargin` / `bottomMargin` | float | per-side margin |

All of them can change while the program runs, and be taken back: `false`, `0` or, for
`flexGrow` and `flexShrink`, `-1` is the same as not setting it. A side with its own
margin does not get `margins`, also with `Tui.leftMargin: 0`.

`Tui.alignSelf` takes the **same `Tui.Align*` tokens** as the container's
`alignItems` (`Tui.AlignAuto`, `Tui.AlignFlexStart`, `Tui.AlignCenter`,
`Tui.AlignFlexEnd`, `Tui.AlignStretch`, `Tui.AlignBaseline`, …). `Tui.AlignAuto`
(the default) means "inherit the parent's `alignItems`".

```qml
Hbox {
    Tui.fillWidth: true
    Label  { text: "left" }
    Item   { Tui.fillWidth: true }        // spacer pushes the next item right
    Label  { text: "right"; Tui.alignSelf: Tui.AlignFlexEnd }
}
```

### Explicit width/height

Setting `width`/`height` directly fixes a cell size and opts the item out of
self-measuring. Most of the time prefer the attached properties (they survive a
resize); use explicit sizes for fixed chrome like a 1-row status bar.

## How sizing resolves

A leaf widget (Label, Button, …) **self-measures**: it reports its natural cell
size to Yoga via a measure function, so text leaves are as wide as their text.
A container's size comes from its children plus padding/spacing. `fillWidth`/
`flexGrow` then redistribute leftover space. On a terminal resize the whole tree
re-lays-out against the new `Screen.columns`/`Screen.rows`.

> A Yoga node can have a measure function **or** children, never both. A widget
> that gains author children automatically drops its measure func and becomes a
> plain container (its intrinsic content moves into an internal child). This is
> what makes `Button { Spinner {} }` composition work — see
> [Skins § Composition](12-skins.md#composition).

## Borders and padding

Any item can draw a box border, which reserves a 1-cell ring for itself. `padding` is
the space inside of that, so with both a child starts at `1 + padding`:

```qml
Vbox {
    border: true
    borderTitle: "Settings"
    borderFg: 0x888888
    Label { text: "inside the box" }
}
```

The same holds for a widget: a `Label` or a `List` with `border: true` or a `padding` draws
its content inside of them, and is that much larger if it has no size of its own.

Border characters and colors are themable — see
[Theming § Glyphs](11-theming.md#glyphs) and the `border` color role.

## Notes

- **Cells, not pixels.** All geometry is integer terminal cells; wide
  (double-width) glyphs occupy two columns and the layout accounts for it.
- **Re-layout is automatic.** Changing a sizing property, model, or text
  schedules a relayout + repaint; you don't call anything by hand.
- **`x`, `y`, `width`, `height` are the result of the layout** when they are read, and
  signal every change, so they work in bindings: `text: box.width > 40 ? long : short`.
  What such a binding changes is laid out again before the frame is drawn. `x` and `y`
  are written relative to the parent and read as the place on the screen (in a
  `ScrollView`: in its content).
- See also: `examples/tui/tui-columns.qml`, `tui-grid.qml`, `tui-center.qml`,
  `tui-stack.qml`, and `tui-dashboard.qml` for a fuller layout.
