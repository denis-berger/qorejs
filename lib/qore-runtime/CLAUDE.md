# qore-runtime — host layer

## Module loader

CommonJS `require(path)`: resolve relative to caller, then `moduleSearchDirs()`
(`require.h`, shared with `importModule`): `QOREJS_PATH` (colon-separated),
`<exe-dir>/../lib/qorejs/js` (`QOREJS_JS_RELDIR`, prefix installs), then
`/usr/lib/qorejs/js`. `.js`/`.json` only; cache by
realpath; shebang stripped. `qore:<name>` dlopens the plugin from the QML import
paths (`Qore/<Seg>/qmldir`'s plugin, else `libqore-<name>.so` for a
require-only shim like lognet), returns a namespace of Q-prefixed constructors, installs NO globals;
missing plugin throws at `require`. `qrc:/`/`:/` loads from Qt resources (cache
key = `:/` path, `__dirname` e.g. `:/qorejs`) — how embedded hosts reach
`lib/device-proxy.js`. `importModule` has no such branch, and refuses (TypeError)
a path that already runs as a script (`require()`d, or the main script) — V4
quirk #39 would segfault (`RequireHost::compiledAsScript`, wired by
`setRequireHost` in runtime-setup and worker). Relative paths start at the calling
CommonJS module (its wrapper has its own `require`/`importModule`), else at
`RequireHost::rootDir()`, which `Session::load()` moves to the document.

## Runtime globals (full)

```js
argv                                    // string[] of script args
__filename, __dirname                   // strings, per-script
exit(code = 0)                          // QCoreApplication::exit
require(path)                           // CommonJS loader
setTimeout(fn, ms, ...args) -> handle
setInterval(fn, ms, ...args) -> handle
clearTimeout(handle); clearInterval(handle)
signalToPromise(obj, signalName) -> Promise<args>
onSignal(sigName, callback)             // POSIX signal handler
importModule(path) -> namespace         // dynamic ES module load
addImportPath(dir)                      // add dir to the engine's QML import path
                                        // (for a module GENERATED at runtime)
importPaths()                           // the engine's QML import path list (the
                                        // serve-web host walks it for module web/)
Session                                 // isolated QQmlEngine on THIS thread + tracker (quirk #22):
                                        // new Session() -> .valid/.errorString/.loaded,
                                        // compile(url), load(url, props), evaluate/evaluateLogged/
                                        // isComplete/complete/signature (Repl forwarders),
                                        // get/set/invoke/on(signal, cb), setGlobal(name, value),
                                        // addImportPath(dir), rootDir (r/w, require("./x")),
                                        // rootHas(url, prop) (QQmlIncubator aborted in
                                        // setInitialState(): objects made, nothing of it runs),
                                        // destroy(); signal quitRequested(code)
                                        // for its Qt.quit()/Qt.exit(), which end nothing by themselves.
                                        // NO QJSValue crosses the seam (plainCopy()/toEngine()
                                        // in session.cpp); functions and session QObjects are
                                        // refused; destroy() is QML's own; no exit
                                        // global inside; live-engine cap QOREJS_MAX_SESSIONS (16)
tui                                     // ONLY under `qorejs -i` on a TTY:
                                        // open(url[,props])->Promise fullscreen modal TUI over the
                                        // live engine state, close(), busy(). Nested modals refused.
WasmFs                                  // ONLY in the wasm remote-state host: persist() flushes the
                                        // IDBFS cache dir to IndexedDB (coalesced, fire-and-forget).
WasmPage                                // ONLY in the wasm remote-state host: notify(event, detail) -> page `__qoreOnHostEvent`; events `unauthorized`, `connected`, `disconnected`
                                        // calls the page's window.__qoreOnHostEvent (pairing prompt).
repl                                    // shared REPL eval core: evaluate(src)->display,
                                        // evaluateLogged(src)->{result,log}, isComplete(src)->bool,
                                        // complete(text,cursor)->{start,prefix,common,candidates},
                                        // signature(text,cursor)->{callee,signatures},
                                        // schemaOf(obj)->{propName:{type,values?,numbers?,readOnly,notify?}}
                                        //   (readable Q_PROPERTYs in cli field-type vocabulary; backs cli.qobject),
                                        // interfaceOf(obj,includeInherited?)->{typeName,properties,signals,methods,enums}
                                        //   (raw metaobject type names — the tui-remote InterfaceDesc)
```

## Quirks (numbers per `plans/014-v4-quirks.md`)

22. **Tracker is per-THREAD**: several engines on one thread share ONE tracker
    (`installRuntimeOn(engine, tracker, opts)`).
23. **ES modules run only via `importModule()`**; what one throws while running is
    only in `hasError()`/`catchError()` — go through `importJs()`.
24. **Construct a Worker's `QQmlEngine` inside the thread's started-lambda**,
    not via `moveToThread()`.
25. **`Worker::terminate()` must NOT chain `finished -> deleteLater`** (segfault).
    The worker function is the thread's `run()`, never a slot on `started()` with
    a main-thread context (that ran every worker on the main thread). The threads
    share only `JsWorker::Link`. Errors go through its `errors`: what becomes of them is
    decided on the host's thread, where `onerror` may be set after the worker failed.
26. **Worker messages are JSON**: circular ⇒ `TypeError`; functions/`undefined`/
    `Symbol` silently DROPPED; no `Date`/`Map`/`Set`/`QObject`.
31. **A Worker with `onmessage` must `tracker.retain()`** (no idle auto-quit);
    `terminate()` quits the loop directly (`worker.cpp`).
33. **`.then` from C++ on a held promise never fires** — route through a temp
    global and `.then` inside a fresh `evaluate` (`Repl::evaluate`).

A QObject two engines have wrapped: when one engine goes, Qt also drops the other's
hold, and the next wrapper to be collected deletes the object. So a parentless
host object lent to a Session is parented to the host engine (`JsSession::lend`).

Teardown order, for every engine: `JsWorker::stopAll(engine)`, engine, tracker
(destructors release it), all before `QCoreApplication` (`OwnedRuntime`). Never
leak the engine: unclosed files lose their data. Hard exit: see
`lib/qore-core/CLAUDE.md`.
