# TUI Overlays & Dialogs

`Popup` is a floating overlay — a modal dialog, menu, or toast — that is
declared inside a `Screen` but stays out of its parent's flex flow and is
painted last, on top of everything. It owns focus while open and restores it on
close.

> **Fullscreen `Screen` only** — `InlineRegion` does not support overlays
> (a `Popup` there warns and stays closed).

## Quick start

```qml
import QtQml
import Tui

Screen {
    Vbox {
        Button { text: "Open"; focus: true; onClicked: dlg.open = true }
    }

    Popup {
        id: dlg
        border: true
        borderTitle: "Confirm"
        Vbox {
            padding: 1
            Label  { text: "Delete the file?" }
            Hbox {
                spacing: 2
                Button { text: "Yes"; focus: true; onClicked: { doDelete(); dlg.close() } }
                Button { text: "No";  onClicked: dlg.close() }
            }
        }
    }
}
```

While `open`, the popup is centered in the terminal, the background is dimmed,
and focus moves inside it. `Escape` (or the buttons) closes it; focus returns to
the `Open` button.

## Properties

| Property | Default | |
|----------|---------|---|
| `open` | `false` | show/hide; the master switch |
| `modal` | `true` | swallow background input while open |
| `closeOnEscape` | `true` | `Escape` closes the topmost popup |
| `closeOnClickOutside` | `false` | a background click closes it |
| `dim` | `true` | dim the background behind the panel |

Methods: `close()`, `toggle()`. Signals: `opened()`, `closed()`.

## Behavior

- **Out of flow.** A `Popup` is positioned absolutely (Yoga
  `position: absolute`), so it never affects the layout of its siblings — declare
  it anywhere inside the `Screen`.
- **Centered, painted last.** After layout the screen's overlay pass draws each
  open popup on top of the normal tree: optional background dim, an opaque panel
  fill, then the popup's subtree.
- **Focus save/restore.** Opening saves the current focus and moves it into the
  popup; closing restores it. Focus traversal (`Tab`/arrows) is **scoped** to
  the topmost popup while it's open — you can't Tab out into the background.
- **Modal input capture.** When `modal`, mouse hit-testing is confined to the
  popup and background clicks are swallowed (and, if `closeOnClickOutside`,
  close it). `Escape` closes the topmost `closeOnEscape` popup before any widget
  sees the key.
- **Stacking.** Multiple popups stack in z-order; each keeps its own saved
  focus, so nested dialogs unwind correctly.

## A non-modal toast

```qml
Popup {
    id: toast
    modal: false
    dim: false
    closeOnEscape: false
    Label { text: "Saved ✓"; fg: 0x00ff00 }
}
// toast.open = true; then a Timer sets toast.open = false after 2s
```

A non-modal popup floats on top but lets the background keep input and the
mouse.

## Menus

A `Popup` wrapping a `List` is the idiomatic dropdown/menu — open it on a key or
click, `accepted()` on the list picks an item and closes:

```qml
Popup {
    id: menu
    List {
        model: ["New", "Open", "Save", "Quit"]
        focus: true
        onAccepted: { choose(currentItem); menu.close() }
    }
}
```

See `examples/tui/tui-menu.qml`.

## Notes

- **Fullscreen only.** Overlays need the whole screen to paint over;
  `InlineRegion.overlaysSupported()` is false.
- **Borders.** A `Popup` with `border: true` reserves its 1-cell ring at
  creation, so content is inset correctly even on the first frame.
- See also: `examples/tui/tui-popup.qml`, `tui-dialog.qml`, `tui-menu.qml`.
