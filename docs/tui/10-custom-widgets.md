# TUI Custom Widgets

Every `Tui` widget is an `Item`, and `Item` is **paint-capable**: it self-sizes
from a content measurement and draws through a painter. So you can author a new
widget entirely in QML — `Item { property string text; onPaintRequested: … }` —
without dropping into C++. This is the QtQuick `Canvas`/`paint()` mental model on
a character grid, and it's the same base the built-in widgets and
[skins](12-skins.md) are built on.

## The minimal custom widget

```qml
import QtQml
import Tui

Item {
    id: badge
    property string text: ""
    property int count: 0

    // self-measure: report natural cell size to the layout engine
    contentHeight: 1
    contentWidth: Render.textWidth(text) + Render.textWidth(" (" + count + ")")

    onPaintRequested: function(p) {
        p.text(0, 0, text, 0xffffff, -1, 0)
        p.text(Render.textWidth(text), 0, " (" + count + ")", 0x888888, -1, 0)
    }
}
```

Drop it into a layout like any widget; it sizes to its text and repaints when
`text`/`count` change (because the bindings read them).

## The painter

`onPaintRequested(p)` hands you a `TuiPainter` — item-local coordinates,
automatically offset to the item's `x`/`y` and clipped to its rect:

| Call | |
|------|---|
| `p.text(col, row, str, fg, bg, attrs)` | draw a string |
| `p.cell(col, row, ch, fg, bg, attrs)` | draw one character: a text with it (`"*"`) or its number |
| `p.fill(ch, fg, bg, attrs)` | fill the whole item rect with a character of one cell |
| `p.width()` / `p.height()` | the item's drawn size in cells |

`fg`/`bg` are `0xRRGGBB` or `-1` (unset → theme/terminal default); `attrs` are
[`Attr`](11-theming.md#attr) bits OR-ed together. Everything is clipped to
the item, so you can't scribble outside it.

## Self-measuring

A leaf widget tells the layout engine its natural size via `contentWidth` /
`contentHeight` (cells). Use `Render.textWidth(s)` — a wcwidth-aware column count
— so wide glyphs measure correctly:

```qml
contentWidth: Render.textWidth(label)
contentHeight: 1
```

> A layout node may have a self-measure **or** children, never both. As soon as
> your `Item` gains child items it stops self-measuring and becomes a flex
> container (`flexDirection`/`spacing`/`padding`/`justifyContent`/`alignItems`
> apply — see [Layout](02-layout.md)). Set `contentWidth/Height` only for a sized
> *leaf*.

## Making it interactive

Custom widgets use the same interaction hooks as everything else:

- **Keyboard** — `onKeyPressed(key, text)` plus `acceptKey()` to consume; set
  `focus: true` to be focusable. See [Focus & keyboard](04-focus-and-keyboard.md).
- **Mouse** — `mouseEnabled` + `onPressed`/`onWheel`/etc. See [Mouse](05-mouse.md).
- **Cursor** — drive the hardware caret via `cursorScreenCol`/`cursorScreenRow`/
  `cursorShape`. See [Text input](06-text-input.md#driving-the-cursor-from-qml).

```qml
Item {
    property string text: "Click"
    signal clicked()
    focus: true
    mouseEnabled: "on"
    contentWidth: Render.textWidth(text) + 4
    contentHeight: 1
    onPaintRequested: function(p) {
        var on = activeFocus
        p.text(0, 0, "[ " + text + " ]", on ? 0 : 0xffffff, on ? 0xffffff : -1, 0)
    }
    onKeyPressed: function(key, text) {
        if (key === Qt.Key_Return || key === Qt.Key_Space) { clicked(); acceptKey() }
    }
    onPressed: clicked()
}
```

That is a working `Button`, authored in pure QML.

## Theming a custom widget

To make your widget palette-aware, resolve theme roles instead of hardcoding
colors. `Item` exposes the resolvers as `Q_INVOKABLE` bridge methods returning
`{ fg, bg, attrs }` maps:

```qml
onPaintRequested: function(p) {
    var s  = resolveRole("base")                 // {fg,bg,attrs}
    var sf = activeFocus ? resolveFocus(s) : s   // overlay the focus role
    p.text(0, 0, text, sf.fg, sf.bg, sf.attrs)
}
```

Other bridges: `resolveThemed(role, fg, bg, attrs)` (overlay explicit props),
`resolveSecondary`, `resolveMuted`, and glyph resolvers (`resolvedButtonOpen()`,
`resolvedToggleOn()`, `resolvedMarker()`, …). This is exactly how the pure-QML
default skin widgets are written — see `lib/tui-qml/*.qml`.

## QML vs C++

A QML widget overrides `onPaintRequested`; a C++ widget overrides
`paint(buf, tier)` and draws through `beginPaint(buf)` — **the same painter**.
From C++ that painter also offers `styledText(col, row, s, base, spans)` — the
shared run-emitter for per-character styling that advances by display width (so
wide glyphs stay aligned); it's what `Label`/`List` use for their
[styled text](03-widgets.md#styled-text). It isn't `Q_INVOKABLE`, so the QML
painter can't call it — hand-emit styled runs from QML instead. The two are
co-equal ways to author appearance. Author in QML by default (it's the default
skin); drop to a C++ widget only for a hot path (the "perf skin"). A `Skin`
lets one document mix both — see [Skins](12-skins.md).

## Notes

- **`Render` singleton.** `import Tui` then call `Render.textWidth(s)`,
  `Render.cellAt(...)`, `Render.detectPalette()`. It's a `QML_SINGLETON`.
- **No-op parity.** An `Item` with no `contentWidth`/content and no children
  measures as empty — adding the paint layer to the base changed nothing for
  existing widgets.
- See also: `examples/tui/tui-qml-widgets.qml`, `tui-qml-gallery.qml`, the
  `lib/tui-qml/` reference widgets, and the design notes in
  `plans/done/007-tui-themes-styles.md`.
