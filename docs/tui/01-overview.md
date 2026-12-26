# TUI Overview

`Tui` is a terminal-UI toolkit shipped as a self-contained QML module. You
describe a screen declaratively — `Screen { Vbox { Label {} Button {} } }` —
and the runtime lays it out (flexbox), draws it as ANSI cells, and dispatches
keyboard/mouse events. It is the QtQuick mental model, retargeted at a
character grid.

> The module has **zero** dependency on qorejs core, so any QML host can use it.

## A first screen

```qml
import QtQml
import Tui

Screen {
    Vbox {
        Tui.fillWidth: true
        padding: 1

        Label  { text: "Hello from Tui"; fg: 0x00ff00 }
        Button { text: "Quit"; focus: true; onClicked: Qt.exit(0) }
    }
}
```

Save as `hello.qml` and run it (see [Running](#running) below). `Tab`/arrows
move focus, `Enter`/`Space` clicks the focused button.

A `Screen` takes over the whole terminal (alternate screen + raw mode), renders
its child tree, and restores the terminal on exit. For a non-fullscreen root
that lives in the bottom N rows, see [Inline mode](09-inline-mode.md).

## The module, and the three hosts

The `Tui` widget set is built into a dynamically loadable QML plugin installed
on the Qt QML import path. It is **host-agnostic** — anything that can run a
`.qml` document and reach the import path can `import Tui`:

| Host | What it is | Links |
|------|-----------|-------|
| **`qorejs`** | the full JS/QML runtime — system bindings, `require`, timers, all the JS globals. Use it when your TUI also scripts the system. | Core + Qml only (Network/Sql/DBus load on demand as `Qore.*` plugins) |
| **`qoreml`** | the minimal sibling: a bare `QCoreApplication` + `QQmlEngine`. The leanest way to run a pure `Tui` document — no JS globals, no system bindings. | Core + Qml only |
| **`qml` / `qmlscene`** | Qt's stock tools. They link QtGui; on a headless box set `QT_QPA_PLATFORM=offscreen`, and prefer `qml` (qmlscene forces a window). | Core + Gui + Qml + Quick |

Because the module is shared, **the same document runs unchanged under all
three**. Write portable QML: use `Qt.exit(code)` and a declarative `Timer`, not
the qorejs-only `exit()`/`setTimeout()` globals — `qoreml` defines none of
those. (Under `qorejs` the globals are available too, but a document that
avoids them runs everywhere.)

## Running

```bash
qorejs hello.qml                 # the full runtime
qoreml  hello.qml                # the minimal host
QT_QPA_PLATFORM=offscreen qml hello.qml
```

Or make the file directly executable with a shebang:

```qml
#!/usr/bin/env qorejs
import QtQml
import Tui
Screen { /* … */ }
```

```bash
chmod +x hello.qml && ./hello.qml
```

A host finds the module because it adds `<exe-dir>/qml` (and the standard
`$QML_IMPORT_PATH`) to the engine's import path. To run against an
uninstalled module, point `QML_IMPORT_PATH` at the directory containing the
`Tui/` plugin.

## What's in the box

| Area | Types | Doc |
|------|-------|-----|
| Root | `Screen`, `InlineRegion` | [Inline mode](09-inline-mode.md) |
| Layout | `Hbox`, `Vbox`, `Grid`, `Stack`, `Tui.*` attached props | [Layout](02-layout.md) |
| Widgets | `Label`, `Button`, `Checkbox`, `RadioButton`/`RadioSet`, `Input`, `TextEdit`, `List`, `SelectionList`, `Tree`, `Table`, `Progress`, `Spinner` | [Widgets](03-widgets.md) |
| Containers | `ScrollView`, `Canvas`, `Viewport` | [Scrolling & clipping](07-scrolling-and-clipping.md) |
| Overlays | `Popup` | [Overlays](08-overlays.md) |
| Dynamic | `Repeater` | [Widgets](03-widgets.md#repeater) |
| Interaction | focus, keyboard, mouse | [Focus & keyboard](04-focus-and-keyboard.md), [Mouse](05-mouse.md) |
| Authoring | `Item`, `TuiPainter`, `Render` | [Custom widgets](10-custom-widgets.md) |
| Styling | `Theme`, `Skin` | [Theming](11-theming.md), [Skins](12-skins.md) |

## The `Screen` root

`Screen` (and its inline sibling `InlineRegion`, see [Inline mode](09-inline-mode.md))
is the root of every TUI. Its surface is documented in full on the topic pages,
but here it is in one place:

| Property | Type | |
|----------|------|---|
| `columns` / `rows` | int (read-only) | current terminal size in cells — bind to these for responsive layout; both update on resize |
| `mouseMode` | enum | `Screen.None` (default) / `Explicit` / `Implicit` — see [Mouse](05-mouse.md) |
| `hardwareCursor` | bool (default `true`) | drive the real terminal cursor for the focused text widget — see [Text input](06-text-input.md#the-hardware-cursor) |
| `theme` / `skin` | `Theme` / `Skin` | app-wide styling — see [Theming](11-theming.md), [Skins](12-skins.md) |
| `lastKey` / `lastModifiers` / `lastText` | int / int / string (read-only) | the most recent key event — see [Focus & keyboard](04-focus-and-keyboard.md#reading-the-last-key) |
| `diffEnabled` | bool (default `true`) | emit only changed cells each frame (diff rendering); set `false` to force full redraws |
| `interceptCtrlC` | bool (default `true`) | `false`: `Ctrl+C` is a key like any other, no `interrupted()` |
| `quitOnInterrupt` | bool (default `true`) | `false`: the handler of `interrupted()` decides whether the program ends |
| `regionHeight` / `clearOnExit` | int / bool | **`InlineRegion` only** — see [Inline mode](09-inline-mode.md) |

| Signal | When |
|--------|------|
| `keyPressed(key, text)` | a key arrived — the global key hook ([Focus & keyboard](04-focus-and-keyboard.md#handling-keys)) |
| `resized()` | the terminal was resized (`columns`/`rows` already updated) |
| `interrupted()` | `Ctrl+C` — wire it to `Qt.exit()`; at the local terminal the process ends after it anyway, unless `quitOnInterrupt` is `false` |

Methods `inspect()` and `lastOutputString()` are introspection hooks for tests —
see [Running & testing](13-running-and-testing.md).

> **Don't `console.log` from a fullscreen `Screen`.** Under qorejs `console.log`
> writes to stdout, which *is* the alternate screen — so it scribbles over your
> UI. Use a file, or run an [`InlineRegion`](09-inline-mode.md) (which redirects
> `console.*` into the scrollback above the live region). See
> [Running & testing](13-running-and-testing.md#debugging).

## Non-visual children

`Tui` items take their default content as `data`, which routes visual
`Item`-derived children into the layout tree and everything else into
resources. So you can drop non-visual QtQml elements (`Timer`, `Binding`,
`Connections`) and registered Qore bindings (`Process`, `TcpSocket`, …)
**directly** inside a `Screen` or any container:

```qml
Screen {
    Vbox { Label { id: clock } }
    Timer { interval: 1000; running: true; repeat: true
            onTriggered: clock.text = new Date().toLocaleTimeString() }
}
```

(The async bindings — `Process`, `TcpSocket`, etc. — live in the qorejs-owned
`Qore` URI: `import Qore`. They are not part of the host-agnostic `Tui` module.)

## Notes

- **No QtQuick.** `Tui` renders to a terminal, not a window; it pulls in only
  `Core` + `Qml`. Don't mix in `import QtQuick` types.
- **Versionless imports.** Write `import Tui`, not `import Tui 1.0` — Qt 6.5+
  resolves the latest automatically.
- **Rendering is diff-based.** Each frame emits only the cells that changed
  (`Screen.diffEnabled`, on by default); a dimension change forces a full
  redraw. You never call render by hand — changing a property, model, or text
  schedules it.
- See also: `examples/tui/` (40+ runnable documents), the per-topic docs linked
  above, and [Running & testing](13-running-and-testing.md).
