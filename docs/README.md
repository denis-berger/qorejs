# qorejs documentation

qorejs is a standalone `#!/usr/bin/env qorejs` interpreter built on Qt6's
`QQmlEngine` (the V4 engine) — a JavaScript/QML runtime for system scripting on
embedded Linux, with **zero marginal footprint** on systems already shipping Qt6.
It also carries `Tui`, a host-agnostic terminal-UI toolkit, and `Wui`, its web
sibling. How one led to the other, with one example for all of it, is in the
[README of the project](../README.md#where-it-comes-from).

> **The JS API surface is Qt's API surface.** Scripts use `new QFile(path)`,
> `new QProcess()`, `QSysInfo.kernelVersion()`, signals via `.connect()`. Qt's
> documentation IS the scripting manual; these docs cover only what Qt + JS/QML
> don't already give you.

The docs come in four parts:

## [The qorejs runtime →](qorejs/README.md)

The interpreter, the runtime globals, the module loader, the Qt/​`Qore` API
surface, and the event/error model.

- **[Overview](qorejs/01-overview.md)** — what qorejs is, the three script modes.
- **[Running](qorejs/02-running.md)** · **[Globals](qorejs/03-globals.md)** ·
  **[Modules](qorejs/04-modules.md)**
- **[The Qt surface](qorejs/05-qt-surface.md)** · **[The `Qore` namespace](qorejs/06-qore-namespace.md)**
  (`Sys`/`Crypto`/`Bytes`/`Fs`/`Mime` + the `Qore.Network`/`Sql`/`DBus`/`Serial`/`HttpServer`/`Bluetooth`/`JLink` plugins)
- **[Async & the event loop](qorejs/07-async.md)** · **[The REPL](qorejs/08-repl.md)**
  · **[Logging (`Log`)](qorejs/14-logging.md)** · **[Gotchas (V4 quirks)](qorejs/13-gotchas.md)**
- **[CLI args](qorejs/09-cli-args.md)** · **[Command trees](qorejs/15-cli.md)** · **[Binary data](qorejs/10-binary-data.md)**
  · **[Embedding](qorejs/11-embedding.md)** · **[Packaging](qorejs/12-buildroot.md)**

## [The `Tui` toolkit →](tui/README.md)

A terminal-UI toolkit shipped as a self-contained QML module — describe a screen
declaratively (`Screen { Vbox { Label {} Button {} } }`), and it lays out
(flexbox), draws as ANSI cells, and dispatches keyboard/mouse. **Zero** dependency
on qorejs core, so any QML host can `import Tui`.

- **[Overview](tui/01-overview.md)** · **[Layout](tui/02-layout.md)** ·
  **[Widgets](tui/03-widgets.md)**
- **[Focus & keyboard](tui/04-focus-and-keyboard.md)** · **[Mouse](tui/05-mouse.md)**
  · **[Text input](tui/06-text-input.md)**
- **[Scrolling & clipping](tui/07-scrolling-and-clipping.md)** ·
  **[Overlays](tui/08-overlays.md)** · **[Inline mode](tui/09-inline-mode.md)**
- **[Custom widgets](tui/10-custom-widgets.md)** · **[Theming](tui/11-theming.md)**
  · **[Skins](tui/12-skins.md)** · **[Running & testing](tui/13-running-and-testing.md)**

## [The `Wui` toolkit →](wui/README.md)

Web UIs in QML: HTML elements as QML types (`Page { H1 {} Button {} Input {} }`),
run on the device and rendered by a browser over a WebSocket —
`qorejs --serve-web app.qml`. State and privileged code stay on the device;
every inbound frame is checked against what the page actually offers.

- **[Elements](wui/README.md#elements)** · **[Routing](wui/README.md#routing)** ·
  **[Forms](wui/README.md#forms-the-two-way-idiom)** · **[Styling](wui/README.md#styling)** ·
  **[Client hooks](wui/README.md#client-hooks)**
- **[Shared state](wui/README.md#shared-state)** (one state for all tabs) ·
  **[Clipboard, notifications, sound, position](wui/README.md#capability-elements)** ·
  **[A terminal in the page](wui/README.md#terminal)**
- **[Behind Apache or nginx](wui/deploy.md)** · **[Admin pages from a command tree](wui/cli-web.md)** ·
  **[The engine in the browser](tui/15-device-state.md#serving-the-webassembly-home)**
- Examples to try and change, without an installation: <https://denis-berger.github.io/qorejs/>

## [Internals (contributors) →](internals/README.md)

For hacking on qorejs **itself** — architecture, adding a Qt binding, the
`Qore.*` plugin model, the runtime/event layer, TUI internals, the V4 quirks, and
the build/test harness. The readable companion to `CLAUDE.md`.

- **[Architecture](internals/01-architecture.md)** · **[Adding a binding](internals/02-adding-a-binding.md)**
  · **[The `Qore.*` plugins](internals/03-plugins.md)**
- **[Runtime & events](internals/04-runtime-and-events.md)** · **[TUI internals](internals/05-tui-internals.md)**
  · **[Working with V4](internals/06-v4-quirks.md)** · **[Build, test & release](internals/07-build-test-release.md)**

## Beyond the docs

- **[Release notes](release-notes.md)** — what is new, and what can break a script.
- **Runnable examples** — [`examples/`](../examples/) (scripts) and
  [`examples/tui/`](../examples/tui/) (40+ TUI documents),
  [`examples/wui/`](../examples/wui/) (web UIs).
- **Design notes** — [`plans/`](../plans/) (active) and `plans/done/` (archived).
- **Architecture & roadmap** — the top-level `CLAUDE.md`.
