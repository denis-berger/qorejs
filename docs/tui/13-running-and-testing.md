# TUI Running, Testing & Troubleshooting

How to run a `Tui` document on a real terminal, on a headless box, and under a
test harness — plus the gotchas that bite first.

## Running

```bash
qorejs app.qml                       # the full JS/QML runtime
qoreml  app.qml                      # the minimal Core+Qml host
QT_QPA_PLATFORM=offscreen qml app.qml
```

A host finds the `Tui` module because it adds `<exe-dir>/qml` (and the standard
`$QML_IMPORT_PATH`) to the engine's import path. To run against an uninstalled
build, point `QML_IMPORT_PATH` at the directory containing the `Tui/` plugin.
See [Overview § Running](01-overview.md#running) for the shebang form and the
three-host table.

## Headless / non-interactive

A `Screen` needs a terminal. If stdout is **not** a TTY (a pipe, a CI log, a
redirect), `Screen` does not throw — it warns `Tui: stdout is not a terminal`
and skips taking over the terminal, so the rest of the document still
constructs and runs. That keeps load-time tests working, but you won't see a
live UI. To render off a real terminal:

- **The stock `qml`/`qmlscene` tools link QtGui** and want a display. On a
  headless box set `QT_QPA_PLATFORM=offscreen`, and prefer `qml` (qmlscene
  forces a window). `qorejs`/`qoreml` link no GUI and need no platform plugin.
- For golden-output tests, drive the document under a PTY (so `isatty` is true)
  or read the rendered buffer directly with `inspect()` — see
  [Testing](#testing).

A `Screen` constructed on a worker thread throws (`Tui: cannot be constructed on
a worker thread`) — the root must live on the main thread.

**Multiple roots per process.** Only the *interactive local terminal* is a
singleton: at most one `Screen`/`InlineRegion` may drive the controlling terminal
(a second throws `Tui: only one controlling-terminal Screen or InlineRegion per
process`). Roots bound to another endpoint — a socket/pipe via the `ttyDevice`
property, or `QOREJS_TTY=buffer` in tests — own no controlling terminal and
coexist freely, so one process can serve many screens on one event loop (e.g. a
`Screen` per TCP connection). `console.log` capture still routes to the local
terminal only.

## Terminal restore

On a clean exit (`Qt.exit()`, top-level completion) the root restores the
terminal: alternate screen off, raw mode off, mouse tracking off, and the cursor
shape reset (`ESC[0 q`) so an overwrite-mode block cursor never leaks. This also
runs if the process is torn down normally.

A **hard** kill (`SIGKILL`, a crash that skips destructors) can leave the
terminal in raw mode / alt-screen. Recover with:

```bash
reset      # or: stty sane; tput rmcup; printf '\033[0 q'
```

If you crash often during development, run inside a fresh shell or a `tmux`/
`screen` pane you can kill.

## Debugging

**Do not `console.log` from a fullscreen `Screen`.** Under qorejs `console.log`
writes to stdout, which is the alternate screen — the text lands *on top of*
your UI and stays there: a frame draws only the cells that changed. Options:

- Run an [`InlineRegion`](09-inline-mode.md) instead — it redirects
  `console.log`/`warn`/`error` into the native scrollback above the live region
  (warn/error get a styled prefix), so ordinary logging is safe.
- From a `Screen`, log to a file:

  ```js
  // qorejs only (uses Qt bindings); not portable to qoreml
  const f = new QFile("/tmp/tui.log"); f.open(QIODevice.Append | QIODevice.Text);
  function dbg(s) { f.write(s + "\n"); f.flush(); }
  ```

- Or tail the last rendered frame with `lastOutputString()` (raw ANSI) /
  `inspect()` (plain text) from a `Timer`.

## Testing

A root exposes two introspection hooks — no terminal required, ideal for
assertions:

| Method | Returns |
|--------|---------|
| `inspect()` | the current cell buffer as **plain text** — one row per line, trailing blanks trimmed, control chars rendered as spaces, wide-glyph continuation cells skipped. The human-readable view of the screen. |
| `lastOutputString()` | the **raw ANSI bytes** of the last emitted frame (what actually went to the terminal, including escape sequences). |

```qml
Screen {
    id: screen
    Vbox { Label { text: "Ready" } }
    Component.onCompleted: {
        // golden-text assertion, no PTY needed
        console.error(JSON.stringify(screen.inspect()));   // "Ready"
        Qt.exit(0)
    }
}
```

The `Render` singleton adds cell-level introspection for unit tests:

| Call | |
|------|---|
| `Render.cellAt(spec)` | inspect a single rendered cell |
| `Render.renderDiff(spec)` | the diff frame between two cell buffers |
| `Render.textWidth(s)` | wcwidth column count of a string |
| `Render.detectPalette()` | the detected terminal color tier |

The repository's own suite (`tests/tui/*.sh`) mixes both styles: `inspect()`-based
golden comparisons for layout/paint, and PTY-driven scripts (typing keys,
asserting `accepted()` fired, checking the emitted DECSCUSR cursor) for
interaction. See `tests/run-tests.sh`.

### Headless input — no PTY

Interaction tests don't need a real PTY. Set `QOREJS_TTY=buffer` and the `Screen`
selects an in-process terminal double that captures all output and lets you feed
keystrokes and resizes from the script — the full input pipeline (key parser →
focus → widgets) runs, but nothing touches fd 0/1. The root exposes three
forwarders:

| Method | Effect |
|--------|--------|
| `ttySendInput(text)` | inject raw bytes as if typed (escape sequences included) |
| `ttyResize(cols, rows)` | drive a resize (fires the same path as `SIGWINCH`) |
| `ttyCapturedOutput()` | all ANSI bytes written so far (the buffer double's capture) |

```bash
QOREJS_TTY=buffer qorejs test-input.qml
```

```qml
Screen {
    Input { focus: true; onAccepted: { console.error(text); Qt.exit(0) } }
    Component.onCompleted: { ttySendInput("hi\r") }   // types "hi" + Enter, headless
}
```

The suite's `tests/tui/test-tui-buffer-*.sh` (focus / input / tty) drive
interaction this way — faster and more portable than a PTY. `isInteractive()` is
`true` under the buffer double, so the code paths match a real terminal.

## Notes

- **No QtQuick.** Verify a host stays GUI-free with `ldd` — `Tui` pulls in only
  `Core` + `Qml`.
- **Color depth.** The emitter downsamples 24-bit theme colors to the terminal's
  tier (`Render.detectPalette()`); force truecolor with `COLORTERM=truecolor`.
- See also: [Overview](01-overview.md), [Theming § Color depth](11-theming.md#notes).
