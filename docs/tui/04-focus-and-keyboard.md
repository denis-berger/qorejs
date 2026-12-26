# TUI Focus & Keyboard

`Tui` uses a Qt-style focus model: exactly one widget holds **active focus** and
receives keys first; unhandled keys bubble up the parent chain to the `Screen`,
which then drives focus navigation. This page covers focus, `Tab`/arrow
traversal, and writing key handlers.

## Giving focus

A focusable widget gets initial focus with `focus: true`:

```qml
Vbox {
    Input  { focus: true }     // focused at startup
    Button { text: "OK" }
}
```

`focus` says that the item can have the keyboard; `activeFocus` is the read-only truth
(only one item in the tree has it). A change of `focus` to `true` also asks for the
keyboard. For an item that has `focus: true` already, call `forceActiveFocus()`:

```qml
Input { id: user; focus: true; onAccepted: pass.forceActiveFocus() }
Input { id: pass; focus: true }
```

The focus is never on something that is not there. When the item that has it is hidden
(itself, or a container it is in, such as the last page of a `Stack`), destroyed, or gets
`focus: false`, the nearest item that can have it gets it: first what follows in the same
container, then what is before, then further out. An item that is not shown gets the
focus only if the next frame shows it. The focused widget paints a highlight (reverse-video by
default, or the theme's `focus` role).

## Traversal

| Key | Action |
|-----|--------|
| `Tab` | next focusable widget (tree order) |
| `Shift+Tab` | previous focusable widget |
| `↑ ↓ ← →` | focus the nearest focusable neighbour in that direction |

**Tab order** follows the document tree. **Arrow navigation** is geometric: from
the focused item, the `Screen` picks the nearest focusable widget in the
pressed direction by Yoga geometry (half-plane filter → perpendicular-overlap
preference → nearest-edge distance → tree order; no wrap-around).

Arrow nav only triggers when an **unmodified** arrow key reaches the `Screen`
unhandled. Widgets that consume arrows internally — `Input`, `TextEdit`, `List`,
`Table`, `ScrollView` — own them fully: focus does not escape them on an arrow
at a boundary. Leave such a widget with `Tab`.

```qml
Hbox {
    Button { text: "Left";  focus: true }
    Button { text: "Right" }     // press → to focus
}
```

A widget that is scrolled out of a `ScrollView` is reached with `Tab`, and the view
scrolls to it; `forceActiveFocus()` does the same. The arrows go only to what is seen. While an item in a [`Popup`](08-overlays.md) has the focus, traversal is scoped to the
popup; behind a modal one nothing can have it.

## Handling keys

Two layers, mirroring QtQuick.

### `onKeyPressed` (any item)

Every `Item` (and the `Screen`) emits `keyPressed(int key, string text)`. On the
`Screen` it's a convenient global hook:

```qml
Screen {
    onKeyPressed: function(key, text) {
        if (text === "q") Qt.exit(0)
    }
}
```

- `key` — for a character its code point (`"a".charCodeAt(0)`, `0x20ac` for `€`); for
  any other key the Qt key code, as `Key.Up` or `Qt.Key_Up`. With `Ctrl` a letter is
  its control byte (`Ctrl+A` is `1`), and `Ctrl+Space` is `Key.Null`.
- `text` — the typed character (empty for non-text keys). With `Ctrl` it is the
  letter, so look at `lastModifiers` where that matters.

A terminal does not send every combination. `Ctrl+I`, `Ctrl+M` and `Ctrl+H` are the
bytes of `Tab`, `Enter` and `Backspace` and arrive as these, and `Alt` with a key is
the same as `Escape` and the key right after it (within 50 ms).

### Consuming a key: `acceptKey()`

A `keyPressed` handler that calls `acceptKey()` **consumes** the key — it stops
bubbling and does not trigger focus navigation:

```qml
Item {
    focus: true
    onKeyPressed: function(key, text) {
        if (key === Qt.Key_Left) { scrollLeft(); acceptKey() }   // swallow ←
        // other keys fall through to the parent / focus nav
    }
}
```

This is the declarative equivalent of a C++ widget's `keyEvent()` returning
`true`. Without `acceptKey()`, the key bubbles up after your handler runs.

### Claiming Tab: `acceptsTab`

Normally `Tab` drives focus traversal and never reaches a widget. Set
`acceptsTab: true` to deliver `Tab` to the focused widget instead (so it can
insert a tab, like `TextEdit` does unless it is `readOnly`). `Shift+Tab` still leaves it:

```qml
Item { focus: true; acceptsTab: true
       onKeyPressed: function(key, text) {
           if (key === Qt.Key_Tab) { insertTab(); acceptKey() }
       } }
```

## Dispatch order, in full

1. The focused widget's `keyEvent`/`onKeyPressed` runs first.
2. If unconsumed, the key **bubbles** up the parent chain, each ancestor's
   handler getting a chance. It does not leave a modal `Popup`: only the `Screen`'s own
   `keyPressed` sees all keys, always.
3. If it reaches the `Screen` still unconsumed **and** is an unmodified arrow,
   the `Screen` runs directional focus navigation.
4. `Tab`/`Shift+Tab` (unless a focused `acceptsTab` widget claimed them) run
   next/previous traversal.

`Ctrl+C` raises the `Screen`'s `interrupted()` signal (wire it to `Qt.exit`). At the
local terminal the process ends after that; with `quitOnInterrupt: false` it is up to
your handler, for example to drop a typed line first.

## Reading the last key

The `Screen` exposes read-only `lastKey`, `lastModifiers`, and `lastText`
properties (each with a change signal) — handy for a key-echo debug line:

```qml
Label { text: "last: " + screen.lastText }
```

`lastModifiers` is a set of `Mod.Shift`, `Mod.Ctrl` and `Mod.Alt`, and belongs to the key
of the `keyPressed` that is being handled:

```qml
Screen {
    id: screen
    onKeyPressed: (key) => { if (key === Key.Up && (lastModifiers & Mod.Shift)) extend(-1) }
}
```

## Notes

- **Focus is shared by both roots.** The model lives on the base shared by
  `Screen` and `InlineRegion`, so [inline](09-inline-mode.md) regions navigate the
  same way.
- See also: `examples/tui/tui-focus.qml`, `tui-arrow-nav.qml`,
  `tui-keyecho.qml`, `tui-modifier-display.qml`.
