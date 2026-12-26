# TUI Inline Mode

A `Screen` takes over the whole terminal (alternate screen, raw mode). Sometimes
you want a live TUI that coexists with normal scrollback output — a progress
region at the bottom of a long-running command, a status line, a prompt. That's
`InlineRegion`: a TUI root that owns only the bottom N rows of the **primary**
screen, leaving the scrollback above it intact.

## Quick start

```qml
import QtQml
import Tui

InlineRegion {
    regionHeight: 3

    Vbox {
        Label    { id: status; text: "working…" }
        Progress { id: bar; value: 0; Tui.fillWidth: true }
    }

    Timer {
        interval: 200; running: true; repeat: true
        onTriggered: {
            bar.value = Math.min(1, bar.value + 0.05)
            if (bar.value >= 1) { status.text = "done"; Qt.exit(0) }
        }
    }
}
```

The 3-row region stays pinned at the bottom; anything you `log()` (or
`console.log`) scrolls into the native terminal history above it.

## Properties

| Property | Default | |
|----------|---------|---|
| `regionHeight` | — | number of bottom rows the region owns. It can change: more rows move what is above up into the scrollback |
| `clearOnExit` | `false` | erase the region on exit (vs leave the final frame) |

Methods: `log(text)` — push one or more lines into the scrollback above the live
region. Escape sequences in it are sent as they are, so a message can have colors;
they end with the message.
Signal: `logged(text)`.

## Scrollback logging

`log()` scrolls lines into the terminal's real scrollback, above the live
region — so a build tool can stream messages while keeping a fixed status block
pinned below:

```qml
InlineRegion {
    id: region
    regionHeight: 1
    Label { id: line; text: "starting" }
    Component.onCompleted: {
        region.log("step 1 complete")
        region.log("step 2 complete")
        line.text = "step 3…"
    }
}
```

`console.log`/`warn`/`error` are **auto-redirected** through `log()` (warn/error
get a styled prefix), so ordinary logging from your script lands above the
region instead of corrupting it.

## Screen vs InlineRegion

Both share the same base (`TuiScreenBase`): focus, key dispatch, Yoga layout,
paint, stdin handling, SIGWINCH resize. They differ only in territory:

| | `Screen` | `InlineRegion` |
|---|----------|----------------|
| Terminal | alternate screen, full | primary screen, bottom `regionHeight` rows |
| Scrollback | hidden while running | preserved; `log()` adds to it |
| [Overlays](08-overlays.md) (`Popup`) | supported | **not** supported (unless `fullscreen`, below) |
| `console.log` | ⚠️ writes onto the screen — avoid (see [Running & testing](13-running-and-testing.md#debugging)) | redirected into scrollback via `log()` — safe |
| Use for | full-screen apps | progress bars, prompts, status lines |

Everything else — widgets, layout, focus, keyboard, mouse, theming — works the
same in both. Overlays are the one exception: they need the whole screen to
paint over, so `Popup` warns and stays closed inside an `InlineRegion`.

## Taking the whole terminal temporarily — `fullscreen`

An `InlineRegion` can borrow the entire terminal and give it back:

```qml
InlineRegion {
    id: region
    regionHeight: 1
    // ... later, e.g. to host a modal:
    // region.fullscreen = true    → alt-screen, region == terminal
    // region.fullscreen = false   → back to the bottom rows
}
```

While `fullscreen` is `true` the region behaves like a `Screen`: overlays
(`Popup`) work, and the row above the region is no longer reserved. The normal
buffer is untouched underneath, so the region — and all the scrollback above it
— comes back exactly as it was.

Two things change while it holds the screen:

- **`log()` has no scrollback to scroll into.** Lines are held (bounded) and
  replayed into the scrollback when `fullscreen` goes back to `false`, rather
  than being written over the frame.
- **Overlay support follows the flip**, because it is a property of the terminal
  placement rather than of the QML type.

This is what `qorejs -i` uses to host a modal launched with `tui.open()` — see
[the REPL docs](../qorejs/08-repl.md#launching-a-tui-from-the-prompt--the-tui-global).

## Notes

- **Resize.** SIGWINCH re-lays-out the region against the new width, and `columns` and
  `rows` (of the window) signal it. The row count is `regionHeight`; in a window with fewer
  rows than that it is one less than the window has, until the window is larger again.
- **Portability.** As with `Screen`, prefer `Qt.exit()` and a declarative
  `Timer` so the document runs under `qoreml` too.
- See also: `examples/tui/tui-progress-3.qml` and `tui-prompt.qml`.
