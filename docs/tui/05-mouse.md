# TUI Mouse

`Tui` mouse support is modeled on QtQuick's `MouseArea`: items opt into
hit-testing, receive per-action events (`pressed`/`released`/`positionChanged`/
`wheel`), and unconsumed events bubble to the next participating ancestor. A
single `Screen` property governs whether the terminal reports the mouse at all.

## Turning the mouse on: `Screen.mouseMode`

By default the terminal mouse is **off** — apps that don't ask for it keep
native text selection and never grab the mouse. Enable it with `mouseMode`:

| Mode | Terminal tracking | Which items participate |
|------|-------------------|--------------------------|
| `Screen.None` (default) | off | none |
| `Screen.Explicit` | on (SGR) | only items that opt in with `mouseEnabled: true` |
| `Screen.Implicit` | on (SGR) | every item, unless it opts out |

```qml
Screen {
    mouseMode: Screen.Implicit      // whole app is clickable
    Vbox {
        Button { text: "Click me"; onClicked: log("hit") }
    }
}
```

`Explicit` is the opt-in policy (mark the few interactive widgets); `Implicit`
is the opt-out policy (everything reacts, silence the rest). Widget-level
handlers (`Button.clicked`, `List` row select, `ScrollView` wheel, …) work
under either mode as long as tracking is on.

## Per-item participation: `mouseEnabled`

`mouseEnabled` is **tri-state** (`QVariant`):

| Value | Meaning |
|-------|---------|
| `"inherit"` (default) | defer to `mouseMode` — participate under `Implicit`, not under `Explicit`/`None` |
| `"on"` (or `true`) | participate regardless of mode |
| `"off"` (or `false`) | do not participate — **and** cascade: the whole subtree is disabled |

`effectiveMouseEnabled()` resolves it:

- An `"off"` item, or any `"off"` ancestor, disables the whole subtree (like
  Qt's `enabled`).
- An explicit `"on"` participates regardless of mode, but does **not** propagate
  down to `"inherit"` descendants — so an unmarked `Label` inside an enabled
  container stays click-through.
- `"inherit"` defers to `mouseMode`.

```qml
Screen {
    mouseMode: Screen.Explicit
    Vbox {
        mouseEnabled: "on"            // this panel reacts
        Label  { text: "title" }      // inherits → click-through
        Button { text: "OK" }         // Button handles its own press anyway
    }
}
```

## Events

A participating item emits, each carrying a `TuiMouseEvent`:

| Signal | When |
|--------|------|
| `pressed(ev)` | button down over the item |
| `released(ev)` | button up |
| `positionChanged(ev)` | move while grabbed |
| `wheel(ev)` | scroll wheel |

`TuiMouseEvent` fields: `button`, `x`, `y` (cells, counted as the item's own `x` and `y`:
on the screen, or in the content of the `ScrollView` it is in), `modifiers`,
`wheelDelta`, and `accepted`. `button` is `0` left, `1` middle, `2` right. There are
no events for further buttons (back, forward) and for the wheel sideways.

```qml
Item {
    mouseEnabled: "on"
    onPressed:  function(ev) { console.log("press at", ev.x, ev.y) }
    onWheel:    function(ev) { scrollBy(ev.wheelDelta) }
}
```

### Grab and bubble

- **Implicit grab.** On press the deepest participating item under the cursor
  becomes the grabber; subsequent move/release route to it until the button is
  released — so a drag that leaves the item still reports to it.
- **Bubbling.** `ev.accepted` defaults to `true` (consume). Set it to `false`
  (or call `ev.ignore()`) to let the event bubble to the next participating
  ancestor, Qt-style. If it bubbles all the way out, the `Screen` sees it. The wheel
  bubbles by itself from every item without an `onWheel` handler, so it scrolls the
  `ScrollView` around it.
- **Click-to-focus.** A press also focuses the accepting item if it's focusable, else
  the first focusable item in it — independent of whether the item overrides the press
  handler. A click beside the items of a container that has the focus leaves it.
- **Popups.** A press on an open [`Popup`](08-overlays.md) goes to that, and never to what
  is behind it. Beside a modal one it goes to nobody.

## Built-in widget handlers

These react to the mouse out of the box (tracking must be on), and to a press only of the
**left** button. A press of another one is `pressed(ev)` for a widget that has a handler for
it, as for a menu, and else goes to the item around it.

| Widget | Press with the left button | Wheel |
|--------|-------|-------|
| `Button` | → `clicked` | — |
| `Checkbox` | → toggle | — |
| `RadioButton` | → select | — |
| `List` | select row | scroll |
| `SelectionList` | toggle row | scroll |
| `Tree` | select row, or toggle its branch | scroll |
| `Table` | select row (header-aware) | scroll |
| `ScrollView` | — | scroll |
| `Input` | position cursor at clicked cell | — |
| `TextEdit` | position cursor (wide-char aware) | scroll (moves caret) |

## Notes

- **SGR extended mode.** Tracking uses SGR (`ESC[?1002h` + `ESC[?1006h`), so
  coordinates work past column 223 and the mouse is released cleanly on exit.
- **Migration from < 0.9.** A `Screen` that set `mouseEnabled: true` now sets
  `mouseMode: Screen.Explicit` (keeping per-widget `mouseEnabled: true`) or
  `Screen.Implicit` (and drops them).
- See also: `examples/tui/tui-mouse.qml` (explicit), `tui-gallery.qml`
  (implicit).
