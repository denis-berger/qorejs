# Embedding

A third-party Qt6 app can embed the qorejs runtime by linking the `qore-runtime`
library and calling `installRuntimeOn(engine, tracker, opts)` — without pulling
in the `qorejs` binary's `main()`. `qore-runtime` is the static host layer that
holds the host machinery (require/ESM loaders, worker, runners, timers, exit,
signal-handler, the native dlopen loader) AND is the one target that knows both
the shared plugin contract (`libqore-core.so`) and the Qt bindings
(`qt-bindings`); it wires them onto a `QQmlEngine` you provide.

```cpp
#include "runtime-setup.h"          // from lib/qore-runtime
#include "event-tracker.h"

QQmlEngine engine;
EventTracker tracker;
tracker.setQuitFn([] {});           // host owns the loop — don't let scripts quit it

RuntimeOptions opts;
opts.installExitGlobal   = false;   // no exit() global in the embed
opts.installPosixSignals = false;   // leave the host's signal handlers alone
installRuntimeOn(engine, tracker, opts);

// engine now has the full qorejs surface: globals, require, Qore.*, bindings
engine.evaluate("…");
```

`makeRuntime(scriptPath, scriptArgs)` is the single-engine CLI convenience: it
constructs the `QQmlEngine` + `EventTracker` and calls `installRuntimeOn` for
you (that's what the `qorejs` binary uses). `installRuntimeOn` returns a
`Runtime` struct (`{ engine, tracker, require, esm }`), `makeRuntime` an
`OwnedRuntime`, which deletes engine and tracker when it goes out of scope.

If you own the engine, tear it down in this order: `JsWorker::stopAll(&engine)`
(`worker.h`; a running `Worker` is a thread that must not outlive Qt), the engine,
the tracker, and all of that before the `QCoreApplication`. The tracker has to
outlive the engine: timers, pending promises and signal handlers release their
hold on it when the engine deletes them.

## `RuntimeOptions`

| Field | Default | |
|-------|---------|---|
| `scriptPath` | `""` | sets `argv[0]` / `__filename` / `__dirname`; empty → those globals are skipped |
| `scriptArgs` | `{}` | trailing script args → `argv[1..]` |
| `installExitGlobal` | `true` | install the `exit()` global; turn **off** for an embed (a script shouldn't kill the host loop) |
| `installPosixSignals` | `true` | install `onSignal`; turn **off** to leave the host's signal handling alone. With several engines, a signal goes to the one that asked for it last, and back to the one before when that engine is deleted |
| `maxSessions` | `16` | how many `Session`s may be alive at once |

With both flags off, scripts get the full Qt surface, timers, signals,
`require`, and the `Qore.*` namespace — but can't exit the process or intercept
POSIX signals.

## Shared tracker

The `EventTracker` (the async refcount) is a **per-thread** resource — bindings
store it `thread_local`. The rule that follows:

> **All `QQmlEngine`s running on one thread must share one `EventTracker`.**

To run several engines on the same thread (an embedded REPL beside a host
engine, a multi-tenant script host), construct **one** `EventTracker` and pass
it to every `installRuntimeOn` call. Binding two different trackers on a thread
silently mis-accounts async ops (timers/promises quit at the wrong time);
`registerQtBindings` warns when it detects a mismatch.

The host owns the tracker's **quit policy**: `EventTracker::setQuitFn` controls
what "all async drained" does — the CLI quits the process; an embed typically
installs a no-op (`setQuitFn([] {})`) so script completion can't end the host
loop.

## Exposing host objects

Anything you want scripts to reach must be a `QObject` with `Q_INVOKABLE` /
slot members (V4 only sees those, not plain C++ methods). Expose it on the
engine global:

```cpp
Bus bus;                                                        // host-owned
QQmlEngine::setObjectOwnership(&bus, QQmlEngine::CppOwnership); // no GC
engine.globalObject().setProperty("bus", engine.newQObject(&bus));
```

Use `CppOwnership` when several engines wrap the same object, so no engine's GC
ever deletes it.

## Examples

`examples/embed/` (built when `QOREJS_BUILD_EXAMPLES=ON`, linking `qore-runtime`
only):

- **`shared-tracker.cpp`** — two `QQmlEngine`s on one main thread sharing one
  `EventTracker`, with a host-owned `Bus` exposed to both. The canonical
  supported shape for embedding.
- **`console-server.cpp`** — a TCP socket-REPL server: plain `QTcpServer` +
  `installRuntimeOn`, each connection evaluated via `repl.evaluateLogged` so its
  `console.log` echoes over the socket. (Loopback, no auth — RCE by design.)
- **`repl-window.cpp`** — embedding in a Qt **GUI** (`QApplication` + Widgets):
  a `QLineEdit` + `QPlainTextEdit` REPL sharing the GUI event loop. On a headless
  box run with `QT_QPA_PLATFORM=offscreen`.

## Notes

- Dependency DAG: `app/qorejs → qore-runtime (static) → { qt-bindings →
  libqore-core.so (shared) }`. `libqore-core.so` is the plugin contract
  (`event-tracker`, `promise`, `js-call`, plus the helpers formerly in `qt-bindings-base`)
  — the ONE core surface a dlopen'd `Qore.*` plugin may link. `Worker` now lives
  in `qore-runtime`, which already links `qt-bindings`, so `Worker` threads get the
  full binding surface.
- `installRuntimeOn` adds `<exe-dir>/qml` + `$QML_IMPORT_PATH` to the engine's
  import path (so `import Tui` / `import Qore.*` resolve).
