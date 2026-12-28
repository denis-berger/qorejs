# TUI internals

`lib/tui` is a single C++ `qt_add_qml_module` plugin (URI `Tui`) — the terminal
widget set, layout engine, and ANSI renderer. It has **zero** dependency on
qorejs core, so any QML host (`qorejs`, `qoreml`, stock `qml`) can `import Tui`.
qorejs is just a host: it adds `<exe-dir>/qml` to the import path and imports the
plugin like everyone else — it does not link it.

> For *using* the widgets, read the [`Tui` toolkit docs](../tui/README.md). This
> page is how the plugin works inside.

## Source layout

```
lib/tui/
  tui-screen-base.{h,cpp}   the render/present engine (shared base)
  tui-screen.{h,cpp}        fullscreen Screen root
  tui-inline-region.{h,cpp} InlineRegion root (scrollback-friendly)
  tui-item.{h,cpp}          the base visual node; Yoga node ownership
  tui-layout.{h,cpp}        Yoga flexbox wiring
  tui-painter.{h,cpp}       styled-text / span painting into cells
  tui-popup, tui-repeater, tui-theme, tui-skin, tui-glyphs, tui-attached …
  render/    cell-buffer + ansi-emitter + unicode-width (wcwidth)
  input/     key + key-parser (bytes → KeyEvent)
  terminal/  the terminal abstraction (below)
  widgets/   Label/Button/Input/List/Table/… widget nodes
```

It links Yoga (`${YOGA_LIBRARY}` — `libyoga-dev`) for flexbox and nothing else
qorejs-specific.

## The render pipeline

1. **Layout.** Each visual node (`TuiItem`) owns a Yoga node; `tui-layout.cpp`
   feeds the tree to Yoga, which computes flexbox geometry. Scroll widgets report
   axis-aware measure sizes so a `fillHeight` child shares the bounded axis with
   siblings (`tui::scrollMeasureSize`).
2. **Paint.** Nodes paint styled cells into a back `CellBuffer`
   (`render/cell-buffer.*`) via `TuiPainter` — per-character style runs (spans),
   color, attributes.
3. **Diff + emit.** `TuiScreenBase::doRender()` diffs the back buffer against the
   front, and `present()` turns the diff into ANSI escape bytes
   (`render/ansi-emitter.*`), downsampling 24-bit theme colors to the terminal's
   detected `ColorTier`. Only changed cells are emitted.

`TuiScreenBase` is the shared concrete base for both `Screen` (fullscreen) and
`InlineRegion` (a fixed region above native scrollback); their two once-duplicated
`doRender` bodies were unified into one, with placement hooks
(`overlaysSupported()`, `prepareRegion(termRows)`). `log()` routes its post-scroll
redraw through `present()` via a `m_forceFull` flag, unifying the
first-frame/resize/log paths.

## The terminal abstraction

`Screen` used to talk to fd 0/1 directly; it now goes through a `TuiAnsiTty`
interface (`terminal/ansi-tty.h`) with several implementations, selected in the
`TuiScreenBase` ctor:

| Impl | Selected when | Role |
|------|---------------|------|
| `LocalTtyAnsiTty` (`local-ansi-tty.*`) | `isatty(stdout)` | interactive terminal — raw mode, SIGWINCH, stdin. |
| `HeadlessTty` (`headless-ansi-tty.h`) | stdout not a TTY | piped/CI — fixed 80×24, fd-1 pass-through, no raw/stdin. |
| `BufferAnsiTty` (`buffer-ansi-tty.h`) | `QOREJS_TTY=buffer` | **test double** — captures writes, scripts `sendInput`/`sendResize`, `isInteractive()==true` so the input pipeline runs. |
| `AutoTty` (`auto-ansi-tty.h`) | host sets `ttyDevice` (default `ttyProtocol: "auto"`) | reads the device, picks `TelnetTty` (first byte IAC, or 1 s silence) or `StreamTty`, then forwards. |
| `StreamTty` (`stream-ansi-tty.h`) | `ttyProtocol: "stream"` / chosen by `AutoTty` | a `QIODevice` endpoint speaking the §7.1 frames — socket/pipe (terminal-abstraction §5.3). |
| `TelnetTty` (`telnet-ansi-tty.h`) | `ttyProtocol: "telnet"` / chosen by `AutoTty` | a stock telnet client — IAC negotiation, NAWS size, TTYPE tier. |

`StreamTty` and `TelnetTty` share the base `DeviceTty` (`device-ansi-tty.h`): it owns the
device, and gives a peer up (`closed()`) that leaves more than 8 MiB unread.

A second handshake to a `StreamTty` emits `restarted()`: the peer is empty again and has no mode set. The
screen then sends the alternate screen, the mouse mode and a full frame. A device with a property
`ttyProtocol` of its own (the one of Wui's `Terminal`, `lib/wui/wui-terminal.*`) decides what `"auto"` is.

`LocalTtyAnsiTty` alone returns `ownsControllingTerminal() == true`: there is one
controlling terminal per process, so at most one such `Screen` may exist. Every
other impl returns `false` and multiplies freely — one `Screen` per socket, N on
one event loop.

Above the tty sits `TuiTerminal` (`tui-terminal.*`) — the cell layer that owns the
tty + front/back `CellBuffer`s + `ColorTier` + `KeyParser` + the escape timer +
diff/force logic. `TuiScreenBase` parses input bytes → `KeyEvent`s and renders
cells → ANSI through it. Terminal restore sequences live in
`restore-sequences.h`; raw-mode entry/exit in `raw-mode.*`.

This is a **partially-landed** effort — see
[`plans/011-tui-terminal-abstraction.md`](../../plans/011-tui-terminal-abstraction.md)
for what's done (Slices A/A.1/A.2/B, §5/§5.2/§5.3, §6 registry) and what remains
(client-size handshake §7.1, console→Log fold §7.2, worker-guard dissolution §7.3).

The `s_active` singleton is now a `QSet<TuiScreenBase*>` registry (§6): the
one-per-process guard relaxed to **one-controlling-terminal-per-process** (keyed
on `ownsControllingTerminal()` above), init-success is read per-instance via
`m_initDone`, and the `console.log` redirect targets a dedicated `s_consoleScreen`
installed only by the local terminal. The worker-thread guard stays (a single
event loop runs on the main thread, so it never fires there).

## The skin split

Widget **behaviour** and widget **appearance** are separate plugins:

- **`lib/tui`** (`Tui`) — the C++ widget nodes: focus, keyboard, layout, the
  input/scroll/selection logic. Behaviour only.
- **`lib/tui-qml`** (`TuiQml`) — the default **skin**: pure-QML `.qml` files
  (`DefaultSkin.qml`, `Button.qml`, `Label.qml`, …) that draw each widget's
  appearance on top of `Tui`. No C++.
- **`lib/log-view`** (`LogView`) — a pure-QML consumer composing `Tui.ScrollView`
  + `Log` ([logging](../qorejs/14-logging.md)); no cross-plugin C++ linkage.

The split lets appearance be re-skinned in QML without recompiling, and keeps the
`Tui` C++ core host-agnostic and skin-agnostic.

## Headless testing

A root exposes introspection hooks that need no terminal: `inspect()` (cell buffer
as plain text), `lastOutputString()` (raw ANSI of the last frame), and — under
`QOREJS_TTY=buffer` — `ttySendInput` / `ttyResize` / `ttyCapturedOutput` to drive
interaction in-process. This is the fast, PTY-free path the suite's
`tests/tui/test-tui-buffer-*.sh` use. Details in the user-facing
[Running & testing](../tui/13-running-and-testing.md) page — don't duplicate them
here.

## See also

- [`lib/tui/`](../../lib/tui/) · [`lib/tui-qml/`](../../lib/tui-qml/) · [`lib/log-view/`](../../lib/log-view/)
- [`plans/011-tui-terminal-abstraction.md`](../../plans/011-tui-terminal-abstraction.md) · [`plans/done/001-tui.md`](../../plans/done/001-tui.md)
- User-facing: [`Tui` toolkit docs](../tui/README.md).
