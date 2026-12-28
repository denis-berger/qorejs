# Runtime & the event model

`lib/qore-runtime` is the **host layer** — a STATIC library holding everything
that turns a bare `QQmlEngine` into the qorejs runtime: the globals, the loaders,
the workers, and the wiring that ties `qt-bindings` and `libqore-core.so`
together. `app/qorejs` links it; plugins never do.

## The embed seam

There are two entry points, in
[`runtime-setup.cpp`](../../lib/qore-runtime/runtime-setup.cpp):

- **`installRuntimeOn(engine, tracker, opts)`** — wires the runtime onto an
  engine + tracker you already own. This is the seam a third-party Qt app uses to
  embed qorejs (see [`examples/embed/`](../../examples/embed/) and
  [`docs/qorejs/11-embedding.md`](../qorejs/11-embedding.md)).
- **`makeRuntime(path, args)`** — the single-engine CLI convenience: news up an
  engine + tracker and calls `installRuntimeOn`. This is what `app/qorejs/main.cpp`
  uses.

The first returns a `Runtime { engine, tracker, require, esm }`, the second an
`OwnedRuntime`: the same, but its destructor stops the workers and deletes the
engine, then the tracker. That has to happen before the `QCoreApplication` goes:
an engine that outlives it crashes the process when one of its threads (an
`XMLHttpRequest` in flight, a `Worker`) next runs an event. It is also what closes
the files and removes the temporary directories a script left open.

## The wiring order

`installRuntimeOn` installs pieces in a specific order (some steps depend on
earlier ones — e.g. the singleton aliases need the import paths set first):

1. Script identity globals — `argv`, `__filename`, `__dirname` (skipped when an
   embedding host wires an engine with no backing script).
2. `installExit` (gated by `opts.installExitGlobal`) → `installTimers` →
   `installPromise` → `installSignalHandler` (gated by `opts.installPosixSignals`).
3. `RequireHost` (`installRequire`) → `ModuleLoader` (`installEsmLoader`).
4. `registerQtBindings(engine, tracker)` → `registerQmlBindings()`
   ([Adding a binding](02-adding-a-binding.md)).
5. The `Worker` and `Session` globals.
6. `addHostImportPaths(engine)` — adds `<exe-dir>/qml` and the standard
   `$QML_IMPORT_PATH` so `import Tui` / `import Qore.*` resolve.
7. `aliasQoreSingletons` + `aliasLogSingleton` — expose the host-portable
   `Sys`/`Crypto`/`Bytes`/`Fs`/`Mime` and `Log` singletons as bare JS globals
   (one backing object, two seams). Must run after step 6. Constructing the `Log`
   singleton here also installs its message handler eagerly.
8. The `repl` global — the shared `Repl` eval core ([REPL](../qorejs/08-repl.md)).

## The event model — `EventTracker` and auto-quit

qorejs always runs `QCoreApplication::exec()`. A script exits when the top level
has finished **and** nothing async is pending — accounted by
[`EventTracker`](../../lib/qore-core/event-tracker.h):

- Each async binding calls `retain()` while pending and `release()` when it
  settles. A timer, a `signalToPromise`, a connected socket, a watcher each hold a
  count.
- `topLevelFinished()` is called once the top-level script/component finishes; if
  the count is already zero it schedules a quit.
- The quit is a **5 ms `QTimer::singleShot`, not 0 ms** — a zero-shot fires
  *between* two `.then` microtask steps and kills a promise chain (quirk #5).
  Don't drop the delay.
- `disableAutoQuit()` is called by `exit()` so a user-chosen exit code can't be
  clobbered by a racing auto-quit-with-0.
- `setQuitFn()` overrides what "quit" means — the default is
  `QCoreApplication::quit()` (main thread only); a Worker installs a callback that
  exits its local `QEventLoop` instead.

### The tracker is per-thread

Bindings store the tracker as `static thread_local` (Worker threads run their own
engine + tracker). So the tracker is a **per-thread, not per-engine** resource: to
run several engines on one thread (an embedded REPL beside a host engine),
construct **one** `EventTracker` and pass it to every `installRuntimeOn` —
`registerQtBindings` warns if two different trackers are bound on a thread (quirk
#22). See [`examples/embed/shared-tracker.cpp`](../../examples/embed/shared-tracker.cpp).

`signalToPromise` lives in [`promise.cpp`](../../lib/qore-core/promise.cpp): it
retains the tracker while the promise is pending and releases via
`inner.then(release)`, **not** inside the signal handler — V4 doesn't drain
microtasks before the next Qt event (quirk #4).

## Host machinery — file map

| File | Role |
|------|------|
| `runtime-setup.{h,cpp}` | `installRuntimeOn` / `makeRuntime` — the wiring above. |
| `require.{h,cpp}` | `RequireHost` — CommonJS `require` (relative → `QOREJS_PATH` → `<exe-dir>/../lib/qorejs/js` → `/usr/lib/qorejs/js`; `.js`/`.json`; realpath cache). Owns the `qore:` scheme loader. A `qrc:/` or `:/` request bypasses file resolution and loads straight out of Qt resources — that is how the embedded `--serve-state`/`--remote-state` hosts reach `lib/device-proxy.js`; `importModule` has no such branch (no embedded ES module exists yet). |
| `native-bindings.{h,cpp}` | `NativeBindings` — the `require('qore:<name>')` dlopen loader + `addHostImportPaths` ([Plugins](03-plugins.md)). |
| `esm-loader.{h,cpp}` | `ModuleLoader` — `importModule()` global + `.mjs` main loading (`engine.importModule` is the only way to run `import`/`export`, quirk #23). |
| `runner.{h,cpp}` | `runJsFile` / `runJsEval` — mask the shebang, evaluate, mark `topLevelFinished`; `exitCodeOf` reports what was thrown and catches the hard-exit sentinel. |
| `qml-runner.{h,cpp}` | `runQmlFile` — load `.qml` via `QQmlComponent` from a real `file://` URL. |
| `worker.{h,cpp}` | `JsWorker` — `new Worker()` on a thread (below). |
| `exit.{h,cpp}` | the deferred `exit(code)` global (below). |
| `timers.{h,cpp}` | `setTimeout`/`setInterval`/`clear*`. |
| `signal-handler.{h,cpp}` | `onSignal` POSIX signal wiring. |
| `repl.{h,cpp}` | the shared `Repl` eval core behind `qorejs -i` and the `repl` global. |

## Exit — two kinds

- **`exit(code)` (the global)** is a *request*: deferred to the next loop turn via
  `QTimer::singleShot(0, …)` (because `QCoreApplication::exit()` is a no-op before
  the loop runs — quirk #7) and **sticky** (first call wins — quirk #6). Code
  after `exit()` keeps running to the end of the current `evaluate()`.
- **The hard-exit sentinel** ([`hard-exit.h`](../../lib/qore-core/hard-exit.h)) is
  a *synchronous abort*: a tagged (`\x01qorejs-hard-exit:`) thrown error that
  unwinds the rest of the `evaluate()` at once. `exitCodeOf` in `runner.cpp`
  recognizes it and returns the carried code silently, and `main()` returns
  without entering the loop. `QCommandLineParser.process()` (`--help`/`--version`)
  throws it so it's genuinely terminal in JS mode ([CLI](../qorejs/09-cli-args.md)).

## Worker

`JsWorker` runs a script on a background thread with its **own** `QQmlEngine`,
communicating by JSON-serialized messages. Three things to know when touching it:

- The worker's engine must be **constructed inside the thread's started-lambda**,
  not moved via `moveToThread()` — V4 ties handles to the constructing thread
  (quirk #24).
- The worker function **is** the thread's `run()`. Do not connect it to
  `started()` with the `QThread` as context: that object lives in the creating
  thread, so the whole worker runs there, inside a nested loop (it did until
  2026-12, and every test but `test-worker-thread.js` passes that way).
- The two threads share only `JsWorker::Link`, under its mutex. The worker thread
  never touches the `JsWorker`, which may go first.
- A worker with an `onmessage` handler **retains** its tracker (Web-Worker actor
  semantics) and must be `terminate()`d; a fire-and-forget worker auto-quits when
  its work drains. `terminate()` must **not** chain `finished → deleteLater`
  (races, segfaults — quirk #25); under load a handler-worker that skipped the
  retain quits mid-conversation (quirk #31).
- `terminate()` interrupts running JavaScript (`QJSEngine::setInterrupted`) and
  queues the loop's `quit()`; called directly it is lost before `exec()`.
- A running worker is pinned, so its engine does not delete it. Whoever deletes an
  engine calls `JsWorker::stopAll(engine)` first. A thread stuck in a native call
  is given up after 2 s, and `main()` then leaves through `_Exit`.

## See also

- [`lib/qore-runtime/`](../../lib/qore-runtime/) · [`examples/embed/`](../../examples/embed/)
- [Working with V4](06-v4-quirks.md) — the async/exit quirks in depth.
- User-facing: [Async & the event loop](../qorejs/07-async.md) · [Embedding](../qorejs/11-embedding.md).
- [`plans/done/005-interactive-hosting.md`](../../plans/done/005-interactive-hosting.md).
