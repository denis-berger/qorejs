# TUI Scrolling & Clipping

When content is bigger than the space for it, you need a **viewport**: a region
that clips its children and shows a scrollable window onto them. `Tui` provides
`ScrollView` (a ready scrollable box), `Canvas` (an isolated draw region), and
`Viewport` (the shared base).

## ScrollView

A container that clips its children to its own rectangle and scrolls a larger
content area through it.

```qml
ScrollView {
    Tui.fillWidth: true
    Tui.fillHeight: true
    showScrollBar: true

    Vbox {
        Repeater { model: 100; delegate: Label { text: "line " + index } }
    }
}
```

| Property | | |
|----------|---|---|
| `scrollX` / `scrollY` | int | scroll offset in cells (from `Viewport`). What is too large goes to the end, also of content that was added just before |
| `atYEnd` | bool | read-only: the last row is seen (from `Viewport`). A view that follows its content asks this before the content grows |
| `contentWidth` / `contentHeight` | int | size of the scrollable content |
| `showScrollBar` | bool | draw a vertical scrollbar thumb (default `true`). It takes the last column while the content is higher than the view; the content gets one less |

Behavior: arrow keys and the mouse wheel scroll it (it consumes its arrows, so
focus stays inside until `Tab`); the scroll offset is clamped to the content
bounds; the scrollbar thumb uses the theme's `muted` role and `scrollbar` glyph.

On a unicode terminal the thumb is **proportional** (its length tracks the
visible fraction) and glides at **half-cell** precision via the half-blocks
`▀▄█`, so long content scrolls smoothly instead of snapping row-to-row. (Eighth
precision isn't possible here: Unicode has lower-eighth blocks but no matching
upper-eighth set, so a thumb's top edge can only land on a half-cell boundary.)
The `scrollbar` glyph presets remain explicit opt-outs: `full-block` keeps a
chunky whole-cell `█` thumb, `pipe` (and any non-unicode terminal) keeps the
single-cell `|`.

The view **follows the focus**: a widget in it that gets the focus with `Tab` or
`forceActiveFocus()` is scrolled into view, also through views in views. The arrows go only to
widgets that are seen. The wheel scrolls away from the focused widget, and a click scrolls
nothing. A new document starts at its top.

## Canvas

An isolated render region for "TUI-in-TUI" — it clips its children, and
additionally lets you draw into it imperatively, into a drawing of its own behind them.

```qml
Canvas {
    id: cv
    Tui.fillWidth: true; Tui.fillHeight: true
    fg: 0xffffff
    Component.onCompleted: {
        cv.clear()
        cv.drawText(2, 1, "drawn programmatically")
        cv.drawCell(0, 0, "*")
    }
    // declarative children are clipped to the canvas too
    Label { x: 5; y: 3; text: "and declarative" }
}
```

Imperative API: `drawText(col,row,text,fg,bg)`, `drawCell(col,row,ch,fg,bg)`, `clear()`.
`ch` is a text with the character, or its number. `fg` and `bg` of the `Canvas` are for what is
drawn without a color. The drawing stays when the size changes, and may be larger than the
`Canvas`, up to 2000 x 2000 cells; what is beyond is not kept. `clear()` empties it.
Canvas combines a programmatic surface with a normal clipped child tree — the
live-editor example renders an editor's output into a `Canvas` preview pane.

## How clipping works

The mechanism is `TuiItem::clipsChildren()` — a virtual that `ScrollView` and
`Canvas` return true for. During the paint walk, a clipping item renders its
subtree into a **buffer-local** space, of which only the window in view exists, and blits
that into the screen, so descendants are bounded by the viewport rect and offset by the
scroll position, and what is out of view costs next to nothing.

Two consequences worth knowing:

- **Containers report a scroll offset.** `contentScrollX()`/`contentScrollY()`
  let the focus navigator map an inner item into absolute screen space through
  its clipping ancestors, and an arrow skip anything fully clipped out.
- **No hardware cursor inside a viewport.** A text widget under a
  `clipsChildren` ancestor renders into the buffer-local space, so it shows its
  painted synthetic cursor, not the real terminal cursor (which can't address a
  clipped sub-surface). See [Text input](06-text-input.md#the-hardware-cursor).

## Viewport

`Viewport` is the shared base (`scrollX`/`scrollY`, clamp, sub-tree paint) that
`ScrollView` builds on. You rarely instantiate it directly — reach for
`ScrollView` for a scrollable box or `Canvas` for an imperative surface.

## Internal scrolling in list & table widgets

`List`, `SelectionList`, `Table`, `Tree`, and `TextEdit` scroll and clip
**internally** when you give them a bounded size (`Tui.fillWidth`/`fillHeight`,
or an explicit width/height). Instead of overflowing their container, a filling
widget is measured against its viewport and scrolls its content inside itself —
a `ScrollView` with no separate wrapper:

```qml
Vbox {
    Label { text: "Header" }                                   // stays put
    List { model: many; Tui.fillHeight: true; focus: true }    // scrolls inside
    Label { text: "Footer" }                                   // not crushed
}
```

A filling scroll widget also **shares** the bounded axis with siblings: it takes
a flex basis of 0 on the axis it fills and grows only into the leftover space,
so a header/body/footer layout keeps the footer visible instead of the body
claiming the whole column. (Cross-axis fill works the usual way.) This is why
the body above doesn't crowd out the footer.

## Notes

- **Sizing.** Give a `ScrollView` a bounded size (`Tui.fillHeight: true` or an
  explicit height) — it's the *window*; its child provides the (larger) content.
- See also: `examples/tui/tui-scrollview.qml`, `tui-scrollable-list.qml`,
  `tui-canvas.qml`, and `live-editor/`.
