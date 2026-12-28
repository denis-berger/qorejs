# qorejs Documentation

qorejs is a `#!/usr/bin/env qorejs` interpreter built on Qt6's `QQmlEngine`
(V4) — a JavaScript/QML runtime for system scripting on embedded Linux, with
zero marginal footprint on systems already shipping Qt6. Start with the
[Overview](01-overview.md), then dive into a topic.

> **The JS API surface is Qt's API surface.** Scripts use `new QFile(path)`,
> `new QProcess()`, `QSysInfo.kernelVersion()`, signals via `.connect()`. Qt's
> documentation IS the qorejs scripting manual. These pages cover only what
> JS/QML + Qt don't already give you: the interpreter, the runtime globals, the
> module loader, the `Qore.*` namespace, and the event/error model.

### Getting started
- **[Overview](01-overview.md)** — what qorejs is, the three script modes, your
  first script.
- **[Running the interpreter](02-running.md)** — the CLI, modes, environment,
  `--help` / `--version`.

### The scripting layer
- **[Runtime globals](03-globals.md)** — `argv`, `__filename`, `exit`, timers,
  `signalToPromise`, `onSignal`, `importModule`.
- **[Modules](04-modules.md)** — `require` resolution, `QOREJS_PATH`, the
  `qore:<name>` plugin scheme, ES modules.
- **[The Qt surface](05-qt-surface.md)** — which Qt classes are exposed, and the
  wrapper deltas (added constructors, renamed methods, enums).
- **[The `Qore` namespace](06-qore-namespace.md)** — `Sys` / `Crypto` / `Bytes` /
  `Fs` / `Mime`, and the optional `Qore.Network` / `Sql` / `DBus` / `Serial` / `HttpServer`
  / `Bluetooth` / `JLink` plugins.

### Behaviour
- **[Async & the event loop](07-async.md)** — auto-quit, signals,
  `signalToPromise`, `Worker`, the V4 quirks every scripter hits, the error
  model.
- **[The REPL](08-repl.md)** — `qorejs -i`: editing, history, search, completion,
  signature help.
- **[Logging](14-logging.md)** — the `Log` plugin: per-category leveled logging,
  runtime gating, file/viewer sinks, `Log.history()`, `hexdump`, `LogView`.
- **[Gotchas (V4 quirks)](13-gotchas.md)** — the platform differences from
  Node/browsers a scripter hits: no `async`/`await`, swallowed `.then` errors,
  `QStringList` not being `Array.isArray`, renamed overloads.

### Reference
- **[CLI arguments](09-cli-args.md)** — `QCommandLineParser` /
  `QCommandLineOption`, auto-help, the hard-exit sentinel.
- **[Command trees](15-cli.md)** — `qorejs/cli`: a RouterOS-like command line, a
  fullscreen view and a web page from one declaration.
- **[Binary data](10-binary-data.md)** — `QByteArray` ↔ `ArrayBuffer`.
- **[Embedding](11-embedding.md)** — `installRuntimeOn` / `makeRuntime`, shared
  tracker, embedding in a Qt app.
- **[Packaging (Buildroot, Debian)](12-buildroot.md)** — `QOREJS_BUILD_*` /
  `BR2_PACKAGE_QOREJS_*`, versioning, the `qoreml` sibling host.

For terminal UIs, see the [`Tui` docs](../tui/README.md). Runnable examples live
in [`examples/`](../../examples/); design notes in [`plans/`](../../plans/).
