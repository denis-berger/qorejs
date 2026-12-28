# Running the interpreter

```sh
qorejs <script> [script-args...]
qorejs -e '<code>'
qorejs -i, --interactive
qorejs --version | --help
```

`<script>` is dispatched by its suffix: `.qml` → QML mode, `.mjs` → ESM mode,
anything else (including `.js`) → JS mode. A leading shebang line (`#!...`) is
stripped, so a script can be `chmod +x` and run directly with a
`#!/usr/bin/env qorejs` line.

## Modes

| Invocation | What runs |
|-----------|-----------|
| `qorejs script.js [args...]`  | JS: the file is evaluated top to bottom. |
| `qorejs script.qml [args...]` | QML: loaded as a `QQmlComponent`; the root's `Component.onCompleted` is the entry point. |
| `qorejs script.mjs [args...]` | ESM: run via `engine.importModule` — the only way to execute `import` / `export`. |
| `qorejs -e '<code>'`          | Evaluate a one-liner (JS). `__filename` is `"<eval>"`. |
| `qorejs -i`, `--interactive`  | The [REPL](08-repl.md). |
| `qorejs --serve <app.qml> [host:port]` | Serve a `Screen`-rooted document over a WebSocket (`tcp://` for a plain socket); clients render it. See [Remote UI](../tui/14-remote.md). |
| `qorejs --remote-ui <host:port>` | Render a remote `--serve` `Screen` on this terminal. |
| `qorejs --serve-state <device.qml> [host:port]` | Expose a device document's state over a WebSocket, no UI. See [Device state](../tui/15-device-state.md). |
| `qorejs --remote-state <host:port> <app.qml>` | Run `app.qml` locally against a remote `--serve-state` device. |
| `qorejs --serve-web <app.qml> [host:port]` | Serve a `Wui` document, or a `Screen` in a page of its own, to browsers. See [Wui](../wui/README.md). |
| `qorejs --discover [seconds]` | List the qorejs hosts announced on the LAN. See [Discovery](../tui/15-device-state.md#discovery). |
| `qorejs --version`, `-v`      | Print `qorejs <version>` and exit. |
| `qorejs --help`, `-h`         | Print usage and exit. |

With no arguments, qorejs prints help and exits 1.

## Script arguments → `argv`

Everything after the script path is the script's arguments. They arrive as the
`argv` global — **Node convention** (`argv[0]` is the script path itself, not the
binary):

```sh
qorejs greet.js blue loud
# inside greet.js: argv = ["greet.js", "blue", "loud"]
```

See [Runtime globals](03-globals.md) for `argv`, `__filename`, `__dirname`.

> `argv` also resolves in QML mode (under qorejs). The host-agnostic `Qore` /
> `Tui` modules define no JS globals, so under the leaner `qoreml` host there is
> no `argv`.

## Environment

| Variable | Purpose |
|----------|---------|
| `QOREJS_PATH` | Colon-separated directories searched by `require` / `importModule` for bare module names (after the caller's dir, before the built-in default). See [Modules](04-modules.md). |
| `QML_IMPORT_PATH` | Colon-separated extra QML import paths (for resolving `import Tui` / `import Qore.*`), searched in that order. qorejs also always adds `<exe-dir>/qml`. |

qorejs runs on a bare `QCoreApplication` (no GUI). If you use the **stock** Qt
`qml` / `qmlscene` tools to run a `Tui` document on a headless box, set
`QT_QPA_PLATFORM=offscreen` (those tools link QtGui); qorejs and `qoreml` do not
need it.

## Console output

`console.log` / `print` (debug/info) go to **stdout**; warnings and errors go to
**stderr**. (Stock Qt sends `console.log` to stderr; qorejs installs a message
handler that routes it to stdout so scripts compose in pipelines.)

## Exit codes

A script exits cleanly when its top level finishes **and** no async work is
outstanding ([why](07-async.md#auto-quit)). Use `exit(code)` (JS) or
`Qt.exit(code)` (QML) to exit explicitly; an uncaught top-level exception prints
a stack to stderr and exits 1.

## Notes

- The `qoreml` sibling binary (`qoreml file.qml`) is the same engine minus the
  batteries — a minimal runner for non-QtQuick `.qml` (e.g. a `Tui` app), with
  no JS globals. See [Packaging](12-buildroot.md#qoreml).
- See also: [`examples/`](../../examples/).
