# Overview

qorejs is a standalone JavaScript/QML interpreter built on Qt6's `QQmlEngine`
(the V4 engine). You write `.js`, `.qml`, or `.mjs` files and run them directly:

```sh
qorejs my-script.js
```

It targets system scripting on embedded Linux (Buildroot-based boards such as
the Raspberry Pi Compute Modules), where Qt6 QML is already shipped — so qorejs
adds **zero marginal footprint**. There is no sandboxing, no JIT tuning, no npm
interop, no TypeScript. The `qorejs` binary links only Qt **Core** + **Qml**.

## The design principle

**The JS API surface is Qt's API surface.** qorejs does not rename or wrap Qt
into a Python/Node-style layer. Scripts use Qt classes as Qt documents them:

```js
const f = new QFile("/etc/hostname")          // a real QFile
f.open(QIODevice.ReadOnly)
print(f.readAll().toString().trim())
f.close()

const p = new QProcess()                       // a real QProcess
p.start("uname", ["-a"])
p.waitForFinished()
print(p.readAllStandardOutput().toString())
```

So **Qt's documentation IS the qorejs scripting manual.** These docs cover only
what Qt + JS/QML don't already give you — the interpreter, the handful of
runtime globals, the module loader, the `Qore.*` namespace, and the event/error
model. For everything else, read the Qt docs for the class in question.

## What qorejs adds

Qt's `QQmlEngine` already gives you `console` / `print`, the `Qt` object
(including `Qt.exit(code)`), property bindings, `JSON`, and a JS engine. qorejs
adds only what JS/QML genuinely lacks:

- **[Runtime globals](03-globals.md)** — `argv`, `__filename` / `__dirname`,
  `exit`, timers (`setTimeout` / `setInterval`), `signalToPromise`, `onSignal`,
  `importModule`, and the `repl` core.
- **[A module loader](04-modules.md)** — CommonJS `require`, the `QOREJS_PATH`
  search path, and the `qore:<name>` scheme for the optional Qt-module plugins.
- **[Exposed Qt classes](05-qt-surface.md)** — `QFile`, `QProcess`, `QDir`,
  `QSettings`, `QTimer`, `QCryptographicHash`, and the rest, as JS globals.
- **[The `Qore` namespace](06-qore-namespace.md)** — stateless helpers
  (`Sys`, `Crypto`, `Bytes`, `Fs`, `Mime`) and the optional `Qore.Network` /
  `Sql` / `DBus` / `Serial` / `HttpServer` / `Bluetooth` / `JLink` plugins.

## Three script modes

One binary, three entry styles — all sharing the same engine and globals:

| Mode | Invocation | Loads via |
|------|-----------|-----------|
| JS   | `qorejs script.js` | `engine.evaluate` |
| QML  | `qorejs script.qml` | `QQmlComponent` (declarative; runs `Component.onCompleted`) |
| ESM  | `qorejs script.mjs` | `engine.importModule` (the only way to run `import` / `export`) |

Plus `-e '<code>'` for a one-liner and `-i` for the [REPL](08-repl.md). See
[Running the interpreter](02-running.md).

### A JS script

```js
// hello.js
print("hello from", QSysInfo.kernelType(), QSysInfo.kernelVersion())
exit(0)
```

### A QML script

QML mode is declarative — the root object's `Component.onCompleted` is the entry
point. The `Qore` / `Tui` modules are host-agnostic (they must also run under
`qoreml`, which defines no JS globals), so in QML use `Qt.exit()` — the engine
built-in — not the qorejs `exit()` global:

```qml
// hello.qml
import QtQml

QtObject {
    Component.onCompleted: {
        console.log("hello from", QSysInfo.kernelVersion())
        Qt.exit(0)
    }
}
```

## Cross-mode composition

Because there is **one** `QQmlEngine` behind all three modes, the modes compose:

- **A `.qml` document can `import "file.js" as Alias`** — native QML JS-resource
  import. qorejs loads `.qml` from a real `file://` URL, so relative JS
  resolution works as in any QML host. See `examples/qml-import-js.qml`.
- **A plain JS script can launch a modal QML/TUI and resume** — the *modal, then
  resume* pattern. Qt's loader builtins are reachable from JS unchanged
  (`Qt.createComponent(url)` → `component.createObject(null, props)` →
  `obj.destroy()`); the host awaits the dialog's result with
  `signalToPromise(dlg, "done")`, then destroys it. The dialog signals completion
  (it must **never** call `Qt.quit()`, which ends the host) and funnels every
  close path through one signal. See `examples/tui-dialog.js` + `examples/dialog.qml`.

## Where to next

- [Running the interpreter](02-running.md) — the full CLI.
- [Runtime globals](03-globals.md) — the globals every script uses.
- [Async & the event loop](07-async.md) — read this before writing anything with
  signals or promises; the auto-quit rule and the V4 quirks trip everyone up.
