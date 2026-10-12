# qorejs — Qt6 JavaScript & QML runtime for embedded Linux scripting

A standalone `#!/usr/bin/env qorejs` interpreter built on Qt6 `QQmlEngine` (V4),
intended as a Python-replacement for system scripting on Buildroot-based
embedded targets (primarily RPi CM3+/CM4S). Zero marginal footprint on
systems already shipping Qt6 QML.

## Design principle

**The JS API surface is Qt's API surface.** Scripts use `new QFile(path)`,
`new QProcess()`, `QSysInfo.kernelVersion()`, signals via `.connect()`, etc.
Qt's documentation IS the qorejs scripting manual. No Python/Node-style
re-naming layer. The runtime adds only what JS/QML genuinely lacks
(`argv`, `__filename`, `exit`, `require`, `setTimeout`, `signalToPromise`).

## Scope

**Out**: sandboxing, JIT tuning, npm interop, TypeScript,
`QQmlApplicationEngine` (deliberate — keep startup minimal, no QtQuick), and
arbitrary user-authored native/dlopen modules. **Exception (settled, see
`plans/done/qt-bindings-modular.md`): dlopen IS allowed for the in-tree first-party
`Qore.*` binding plugins** shipped beside the binary (Network/Sql/DBus/Serial/
HttpServer/LogNet/JLink/Bluetooth) —
they let an image ship only the Qt libs it uses. This reverses the original
blanket "no plugin/dlopen modules" rule for first-party plugins only.

## Architecture decisions (fixed)

Long-form rationale: `plans/done/claude-md-architecture-2026-10.md`.

- **Language**: C++20. **Build**: CMake >= 3.21. **License**: MIT.
- **Qt**: 6.5+, developed against 6.8 (V4 quirks below observed there). The
  qorejs **binary links only `Core` + `Qml`** (NOT `QtQuick`). `Network` /
  `DBus` / `Sql` / `SerialPort` / `HttpServer` / etc. are linked only by the
  optional dlopen'd `Qore.*` plugins (`QOREJS_BUILD_*` CMake options, default ON).
- **Engine**: `QQmlEngine` (NOT `QJSEngine` — want free `Qt` namespace,
  `qmlRegisterType`, bindings; NOT `QQmlApplicationEngine` — pulls QtQuick).
- **Class exposure**: `engine.globalObject().setProperty("QFoo",
  engine.newQMetaObject(&JsFoo::staticMetaObject))` per exposed Qt class.
  Wrappers add `Q_INVOKABLE` constructors stock Qt classes lack. One wrapper
  per pair of files under `lib/qt-bindings/`.
- **Source layout: `lib/` (libraries) + `app/` (executables).** Each a
  self-contained CMake target with own `CMakeLists.txt`, wired by
  `add_subdirectory`; sources globbed (`CONFIGURE_DEPENDS`); deps form a DAG.
  - **`libqore-core.so`** (SHARED) = the plugin contract, the ONE core surface a
    dlopen'd `Qore.*` plugin may touch: `event-tracker`, `promise`, `hard-exit`,
    `gc-pin`, `js-io-device`, `register-util`. Qt-only deps; plugins LINK it
    (one copy, shared state).
  - **`qore-runtime`** (STATIC host layer): timers, require/ESM loaders, worker,
    `Session`, runners, exit, signal-handler, native dlopen loader. Only target
    knowing both `libqore-core.so` and `qt-bindings`; ties them onto a
    `QQmlEngine` via `installRuntimeOn`/`makeRuntime`.
    `qore-runtime → { qt-bindings → libqore-core.so }`; `app/qorejs → qore-runtime`.
  - Embedding: link `qore-runtime`, call `installRuntimeOn` (`examples/embed/`).
  - `app/qoreml` links Qt only. Standalone QML plugins (zero qore-core):
    `lib/tui`, `lib/tui-qml`, `lib/log`, `lib/qore-qml`, `lib/wui`, and pure-QML
    `lib/log-view` (`import LogView`) and `lib/cli-web` (`import CliWeb`).
  - `JsWorker::s_registrar` cycle-breaker is redundant (worker now in
    `qore-runtime`); kept, not load-bearing.
- **TUI is a standalone QML module** (`lib/tui/`, `qt_add_qml_module`, plugin in
  `build/qml/Tui/`, declarative `QML_ELEMENT`/`QML_NAMED_ELEMENT`, not
  `qmlRegisterType`). ANY QML host can `import Tui`. qorejs only adds
  `<exe-dir>/qml` + `$QML_IMPORT_PATH` to the import path — does NOT link it.
  `qoreml` (`app/qoreml/qoreml-main.cpp`) = bare `QCoreApplication` +
  `QQmlEngine`, no globals — leanest Tui runner. Stock `qml` links QtGui: on
  headless box set `QT_QPA_PLATFORM=offscreen`; prefer `qml` over `qmlscene`.
- **The `Qore` URI has two halves, and `Qore.*` are separate plugins.**
  (a) `Process`, `FileSystemWatcher` retain `EventTracker` ⇒ registered
  imperatively by qorejs (`lib/qt-bindings/register-qml-bindings.cpp`),
  qorejs-only; dual-exposed as `new QProcess()` (JS) and `Process {}` (QML,
  `import Qore`). (b) Stateless singletons `Sys`/`Crypto`/`Bytes`/`Fs` live in
  host-agnostic `lib/qore-qml`; qorejs aliases the SAME instances to bare JS
  globals (`aliasQoreSingletons` in `engine-setup.cpp`). (c) Optional Qt modules
  = dlopen'd plugins `Qore.Network|Sql|DBus|Serial|HttpServer|LogNet|JLink|Bluetooth`
  (`lib/qt-bindings/<name>/`). Each `.so` has two doors: `QML_NAMED_ELEMENT`
  types for `import Qore.<Name>` (runs under `qoreml`) AND
  `extern "C" qorejs_register_module(engine, tracker)` for
  `require('qore:<name>')` (`lib/qore-runtime/native-bindings.*`). Tracker
  pointer crosses the boundary. HttpServer API (routes, async handlers,
  `serveStatic`, `stream`, `ws`, `WebSocket` client, `listenTls`,
  `setWebSocketAuth`): see `docs/qorejs/06-qore-namespace.md`.
- **Event loop**: `QCoreApplication::exec()` always runs. Exit via `exit(code)`,
  or auto-quit when top-level done AND `EventTracker` refcount is zero. Each
  wrapper increments tracker while a signal-promise / long op is pending.
- **Error model**: wrapper arg validation calls
  `engine.throwError(QJSValue::TypeError, msg)`. Uncaught top-level exception
  ⇒ stack to stderr, exit 1.
- **Module loader**: CommonJS `require(path)`. Resolve relative to caller, then
  `QOREJS_PATH` (colon-separated), then `/usr/lib/qorejs/js`. `.js`/`.json`
  only; cache by realpath; shebang stripped. `qore:<name>` dlopens the plugin
  from the QML import paths, returns a namespace of Q-prefixed constructors,
  installs NO globals; missing plugin throws at `require`. `qrc:/`/`:/` loads
  from Qt resources (cache key = `:/` path, `__dirname` e.g. `:/qorejs`) — how
  embedded hosts reach `lib/device-proxy.js`. `importModule` has no such branch.
- **Binary data**: `QByteArray` ⇄ JS `ArrayBuffer` (also as signal arg).
  V4 overrides `ArrayBuffer.prototype.toString()` to UTF-8. Writes accept
  `ArrayBuffer`. NOT reliable for a `QByteArray` nested in a `QVariantMap`.

## Script modes

```
qorejs <script.js> [script-args...]   # JS mode: evaluate script in engine
qorejs <script.qml> [script-args...]  # QML mode: QQmlComponent load + run
qorejs <script.mjs> [script-args...]  # ESM mode: engine.importModule()
qorejs -e '<code>'                    # eval one-liner (JS)
qorejs -i, --interactive              # REPL (Tui editing+history on a TTY; cooked-mode if piped)
qorejs --version / --help

# Remote modes — two seams, each a pair (all four are qrc-embedded host docs
# loaded by app/qorejs/remote-mode.cpp; network lives in the dlopen'd plugins):
qorejs --serve <app.qml> [[ws://|tcp://]host:port]   # SCREEN seam: serve a Screen
qorejs --remote-ui [[ws://|wss://|tcp://]host:port]  #   render a remote Screen locally
qorejs --serve-state <device.qml> [host:port] [--web-root <dir>]
                                             # STATE seam: expose a device's state (ws)
                                             #   + a browser UI on the same port (WUI rung 0)
qorejs --remote-state <host:port> <app.qml>  #   run app.qml against a remote device
qorejs --serve-web <app.qml> [host:port] [--web-root <dir>] [--broadcast] [--no-ssr]
                                             # WUI: a `import Wui` document rendered by
                                             #   browsers, one Session per tab (resumable
                                             #   for QOREJS_WEB_GRACE s), or one shared;
                                             #   pages server-rendered + hydrated
```

All modes share ONE `QQmlEngine` (plus per-connection `Session` engines in the
serve hosts). Consequences:
- **`.qml` can `import "file.js" as Alias`** — loaded from a real `file://` URL
  (`qml-runner.cpp`). See `examples/qml-import-js.qml`,
  `tests/test-qml-import-js.qml`. Host-portable: drive the final `Qt.exit(0)`
  from a zero-interval `Timer`, not `Component.onCompleted` (quirk #7 under
  `qoreml` ⇒ hang).
- **Plain JS can launch a modal QML/TUI and resume**: `Qt.createComponent(url)`
  / `createObject(null, props)` / `destroy()`; await via
  `signalToPromise(dlg, "done")` (resolves with arg LIST — unwrap `[0]`).
  Destroying a `Screen` restores the terminal and leaves `s_screens`, so a
  second dialog can open. Dialog rules: never `Qt.quit()` (kills host — signal
  instead); funnel every close path through one `Popup.onClosed` ⇒ exactly one
  `done`. Resolve paths via `__dirname`, not `Qt.resolvedUrl` (CWD-anchored).
  See `examples/tui-dialog.js` + `examples/dialog.qml`, `tests/test-tui-dialog.sh`.

**REPL (`-i`)**: two front-ends over one shared `Repl` core
(`lib/qore-runtime/repl.*`, exposed as global `repl`), chosen by stdin AND
stdout being a TTY.
- TTY ⇒ Tui front-end `app/qorejs/repl-tui.qml` (qrc, `runReplTui`): readline
  editing (in `Input`), Up/Down history (`$HOME/.config/qorejs/history`,
  JSON per line), Ctrl-R search (host-owned in `repl-tui.qml`), TAB completion
  (`repl.complete`, incl. QMetaObject members), signature help
  (`repl.signature`), `ls`-style candidate columns, the `tui` modal global.
- Piped ⇒ cooked-mode reader (`app/qorejs/repl-mode.*`, `QSocketNotifier`).
- Both event-loop-native; EOF abandons pending async (like Node);
  `...` continuation via bracket balancing (`repl.isComplete`); `.exit`, `.help`.
- Keep `Tui` REPL-unaware: the host drives it off generic `Input` signals
  (`upPressed`/`downPressed`/`tabPressed` with `acceptsTab`) and the Screen's
  `keyPressed`. `keyEvent` takes `const tui::KeyEvent&` (`{key, modifiers,
  text}`); QML reads modifiers from `lastModifiers` + `Mod.*`.
- Tests: `tests/test-repl.sh`, `tests/test-repl-tui.sh`,
  `tests/tui/test-repl-modal.sh`. Docs: `docs/qorejs/08-repl.md`.

## Wrapper class pattern

For QObject-derived Qt classes, subclass directly:

```cpp
class JsFile : public QFile {
    Q_OBJECT
public:
    Q_INVOKABLE JsFile() = default;
    Q_INVOKABLE explicit JsFile(const QString& path) : QFile(path) {}
};
```

For **value types** (`QDir`, `QFileInfo`, `QUrl`, `QDateTime`,
`QRegularExpression`): wrap as a **`QObject` subclass with a member**.
Do NOT use `Q_GADGET` — gadget instances have value semantics and
mutations don't persist on the JS-side object.

For **static-utility classes** (`QSysInfo`, `QStandardPaths`): `QObject`
wrapper forwarding statics as `Q_INVOKABLE`, registered via
`engine.newQObject()` (not `newQMetaObject`).

For **enum-only wrappers** (`QIODevice`, `QNetworkReply`): just the enum
mirror, not instantiable.

Registration of the **eager Core+Qml globals** lives in `register-all.cpp`.
Each optional `Qore.*` plugin instead self-registers in its own
`*-entrypoint.cpp` (building a namespace) plus its declarative
`QML_NAMED_ELEMENT` types — so `register-all.cpp` is the source of truth for the
base globals, not for the whole surface.

## Runtime globals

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
                                        // (for a module GENERATED at runtime —
                                        // the startup path list is otherwise fixed)
importPaths()                           // the engine's QML import path list (the
                                        // reader twin of addImportPath; the
                                        // serve-web host walks it for module web/)
Session                                 // isolated QQmlEngine on THIS thread + tracker (quirk #22):
                                        // new Session() -> .valid/.errorString/.loaded,
                                        // compile(url), load(url, props), evaluate/evaluateLogged/
                                        // isComplete/complete/signature (Repl forwarders),
                                        // get/set/invoke/on(signal, cb), addImportPath(dir), destroy().
                                        // NO QJSValue crosses the seam (all QVariant); no exit
                                        // global inside; live-engine cap QOREJS_MAX_SESSIONS (16)
tui                                     // ONLY under `qorejs -i` on a TTY (Tui front-end):
                                        // open(url[,props])->Promise launches a fullscreen modal
                                        // TUI over the live engine state, close(), busy().
                                        // Absent elsewhere — feature-detect with `typeof tui`.
WasmFs                                  // ONLY in the wasm remote-state host: persist() flushes the
                                        // IDBFS cache dir to IndexedDB (coalesced, fire-and-forget).
                                        // Feature-detect with `typeof WasmFs`.
WasmPage                                // ONLY in the wasm remote-state host: notify(event, detail)
                                        // calls the page's window.__qoreOnHostEvent (pairing prompt).
repl                                    // shared REPL eval core: evaluate(src)->display, evaluateLogged(src)->{result,log}, isComplete(src)->bool, complete(text,cursor)->{start,prefix,common,candidates}, signature(text,cursor)->{callee,signatures}, schemaOf(obj)->{propName:{type,values?,numbers?,readOnly,notify?}} (reflects a Qt-wrapped value's readable Q_PROPERTYs in cli field-type vocabulary; backs cli.qobject), interfaceOf(obj,includeInherited?)->{typeName,properties,signals,methods,enums} (the whole QMetaObject in raw metaobject type names — the tui-remote InterfaceDesc)
```

`console`, `Qt.*`, property bindings: from QQmlEngine (do not duplicate).

## Conventions

- **C++ style**: 4-space indent, Qt naming (`camelCaseMethods`, `m_`).
  No exceptions — surface failures via `engine.throwError` or rejected promises.
- **Wrappers stay thin**: `Q_INVOKABLE` constructors + re-exposure of
  non-invokable methods. Wrapper > ~30 lines means something is off.
- **One Qt class per pair of files** under `lib/qt-bindings/`.
- **`register-all.cpp` is the source of truth for the eager Core+Qml globals.**
  Optional Qt-module bindings live in dlopen'd `Qore.*` plugins
  (`lib/qt-bindings/{network,sql,dbus,serial,httpserver,lognet,jlink,bluetooth}`),
  each self-registering in its
  own `*-entrypoint.cpp` (`require('qore:<name>')`) + `QML_NAMED_ELEMENT` types
  (`import Qore.<Name>`); they are NOT added to `register-all.cpp`.
- **Don't shadow `Qt.*`** or **`console`** — free from QQmlEngine.
- **No QtQuick** — verify with `ldd`.
- **QML imports: no version number — ever.** Write `import Tui`, `import QtQml`,
  `import TuiQml as Q` (Qt 6.5+ auto-resolves latest). Every `.qml` file — new
  or existing — must use versionless imports. When editing a file that still has
  versioned imports (`import Tui 1.0`, `import QtQml 2.15`), remove the version
  in the same commit. Versioned imports are legacy; do not add new ones.
- **In QML, use `Qt.exit(code)`**, NOT the qorejs `exit()` global. The
  `Tui`/`Qore` modules are host-agnostic and must run under `qoreml`, which
  defines no JS globals. `Qt.exit` is the engine built-in in any host.
- **Examples are framework stress-tests.** When an example needs something the
  TUI framework lacks, extend the framework rather than working around it.
- **Docs layout**: user-facing docs in `docs/` (TUI under `docs/tui/`);
  `plans/` = active design notes (executed plans are archived under
  `plans/done/`); `CLAUDE.md` = roadmap/architecture record.

## Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
./build/qorejs examples/hello.js
```

**Sudo-free user install** — default prefix is `/usr/local` (CMake default);
override for a no-root install:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build -j
cmake --install build      # no sudo
```

Self-contained at any prefix: the binary's RPATH pins `libqore-core.so`
(absolute `CMAKE_INSTALL_FULL_LIBDIR`), and qorejs adds
`<exe-dir>/../<libdir>/qt6/qml` to the import path at runtime — so the Tui/
Qore QML modules resolve without `LD_LIBRARY_PATH` or `QML_IMPORT_PATH`.
Override `QML_INSTALL_DIR` only for a non-standard Qt layout.

Buildroot: `buildroot/package/qorejs/` uses `cmake-package` infra.

## Git & releases

- **Commit on whatever the current branch is** — no branch-before-commit
  reflex. But **always ask before committing** — finishing a feature is not an
  implicit request to commit.
- **Omit the `Co-Authored-By` trailer** from commit messages and PR bodies.
- **Binary version: single source of truth is `CMakeLists.txt`
  `project(... VERSION x.y.z)`**, injected as `QOREJS_VERSION`/`QOREML_VERSION`.
  Never hardcode a version string. Release checklist: (1) bump CMake `VERSION`;
  (2) update `buildroot/package/qorejs/qorejs.mk` `QOREJS_VERSION` (manual —
  Buildroot can't read CMake); (3) `git tag vX.Y <commit>` (lightweight).

## Testing

`tests/run-tests.sh` iterates `test_*.{js,qml,sh}`, runs each via
`./build/qorejs`, expects exit 0. Supports a `// args: ...` directive.

`lib/test.js` — CommonJS test framework (`ok`/`equal`/`notEqual`/
`deepEqual`/`throws`/`match`/`run`/`summary`). Synchronous only.

`tests/test-examples.js` — runs all examples as subprocesses via QProcess.

## V4 quirks worth knowing before adding bindings

Rules, verified Qt 6.8.2 unless noted. Full probe notes, history and refuted
claims: `plans/v4-quirks.md` ("Full quirk notes"). Some may be stale — re-probe
before letting one constrain a design. Regression suite:
`tests/test-v4-quirks.js`.

1. **Inherited `Q_ENUM`s DO propagate through `newQMetaObject()`** (≥2 hops).
   Subclass the Qt class, don't mirror. Mirror only with NO inheritance
   (`JsIoDevice`, `JsKeys`) or when Qt declares no `Q_ENUM` (`BindMode`,
   serial `OpenModeFlag`, `JsNetworkAccessManager::Operation`) or it's
   `Q_ENUM_NS` (`SslProtocol`). Composition wrappers mirror with `= Qt::X`.
2. **No `async`/`await`** (QTBUG-58620). Use `.then()` chains. Re-probe each Qt bump.
3. **`.connect(fn)` handlers get ALL args of a multi-arg signal.**
   `signalToPromise` resolves with the full arg list. In QML use explicit
   formal params (`onSig: (a,b) => ...`), never implicit injection.
4. **`signalToPromise` releases its tracker via `inner.then(release)`**, not in
   the signal handler (V4 doesn't drain microtasks before next Qt event).
   Don't undo in `lib/qore-core/promise.cpp`.
5. **Auto-quit uses a 5 ms `QTimer::singleShot`, not 0** — 0 kills long
   microtask chains. `event-tracker.cpp::maybeQuit`.
6. **`exit()` is sticky — first call wins.**
7. **`QCoreApplication::exit()` is a no-op before the loop runs**, so `exit()`
   defers via `singleShot(0)` and code after it still runs. `exit(1)` in a test
   client must be followed by `return` (else a later `ALL PASS` = false green).
   `QCommandLineParser.process()` is terminal via hard-exit sentinel
   (`plans/done/hard-exit.md`).
8. **`console.log` → stderr by default**; `main.cpp` handler routes
   debug/info → stdout, warn/error → stderr.
9. **JS global mutation reaches the engine global** (`X=`, top-level `var`,
   `(function(){return this})().X=`). From C++ use
   `engine.globalObject().setProperty(...)`. See #32.
10. **`QStringList` return is not `Array.isArray`** but has full
    `Array.prototype`. Use `Array.from` only where `isArray` is checked.
11. **Overloads dispatch fine by arity and by `int`/`QString` type** — add a
    test per overload. Can't disambiguate `qint64` vs `double` (JS numbers are
    doubles) — one `double` overload routing internally (`js-locale.h`). Never
    name a method `toString` (V4 picks `Object.prototype.toString`) — use
    `format`/`formatNumber`.
12. **Wrapper objects can't be passed as `const JsFoo&`** — use `JsFoo*`,
    `QObject*`, `QString`, or primitives.
13. **`Q_PROPERTY` shadows same-name `Q_INVOKABLE`** — one or the other.
14. **`QFile::atEnd()` is true at once on `/proc` files** — loop on
    `readLine()` length, or `readAll()`.
15. **Forwarding `QTimer::start`?** Declare both `start(int)` and `start()`.
16. **On a raw `QObject*` returned from `Q_INVOKABLE`, only slots + `Q_PROPERTY`
    are visible** — wrap to re-expose public methods (`JsNetworkReplyWrapper`).
17. **Throws inside `.then()` are silently swallowed** — end chains with an
    explicit `exit(0)` or terminal `.catch`.
18. **`QDBusArgument >> QVariant&` only works for variant type `v`** — use typed
    `>>` (`convertDbusArgument()`).
19. **Don't subclass `QDBusInterface`** (dynamic metaobject crashes V4) — compose.
20. **Inherited `QObject` slots are NOT surfaced by `newQMetaObject()`; inherited
    `Q_PROPERTY`s are.** Re-expose needed slots as `Q_INVOKABLE` forwarders.
21. **`Q_ENUM`s on `newQObject()` singletons are not surfaced** — use
    `copyEnumsToJsValue()` (`register-all.cpp`).
22. **Tracker is per-THREAD**: store `EventTracker*` as `thread_local`; several
    engines on one thread share ONE tracker (`installRuntimeOn(engine, tracker,
    opts)`; `registerQtBindings` warns on mismatch).
23. **ES modules run only via `importModule()`**; errors come back as a value
    (`ns.isError()`), not thrown.
24. **Construct a Worker's `QQmlEngine` inside the thread's started-lambda**, not
    via `moveToThread()`.
25. **`Worker::terminate()` must NOT chain `finished -> deleteLater`** (segfault).
26. **Worker messages are JSON**: circular ⇒ `TypeError`; functions/`undefined`/
    `Symbol` silently DROPPED; no `Date`/`Map`/`Set`/`QObject`.
27. **`TuiItem` default property is `data`**: `TuiItem*` → `children`, other
    `QObject*` → `resources` (so `Timer`/`Process` go inside `Screen {}`).
28. **No C++ `eng->throwError()` in `componentComplete()`** — blocks later
    timer/signal dispatch. `qWarning()` non-fatal init failures. (JS `throw` in
    `onCompleted` is fine.)
29. **No two `Binding {}` on one property** — use property expressions.
30. **Bindings fire before `componentComplete()`** — `scheduleRender()`'s
    `m_renderPending` guard handles it; keep it.
31. **A Worker with `onmessage` must `tracker.retain()`** (no idle auto-quit);
    `terminate()` quits the loop directly. `lib/qore-runtime/worker.cpp`.
32. **No `globalThis`** — use `(function(){return this})()`.
33. **`.then` from C++ on a held promise never fires** — route through a temp
    global and `.then` inside a fresh `evaluate` (`Repl::evaluate`).
34. **Attached-type wrappers forward only property reads**, not methods — reach
    methods via a `QObject*` property (`LOG.self.INF(...)`).
35. **QML `console.*` fills `QMessageLogContext` (file/line/function) without
    `QT_MESSAGELOGCONTEXT`; C++ `qC*` doesn't.** Category inference follows the
    EMITTING frame's file — a shared helper logging for a caller must take a
    probe CLOSURE defined in the caller's file. `tests/test-log-inference.qml`.
36. **`QLoggingCategory(const char*)` stores the pointer, doesn't copy** — own
    the UTF-8 for process lifetime (`LogCore::acquireCategory`). Test with
    multi-char names.
37. **No object spread** (`{...t}`) — use `Object.assign({}, t, {x:1})`. Array
    spread, arrows, template literals, `?.`, `??` work.

## SQLite-specific behavior

- QSQLITE returns DATETIME columns as strings, not `QDateTime`. Scripts
  should `new Date(str)` or store epoch ints.
- Duplicate column names in `q.record()` collapse to the last value.
- `q.size()` is `-1` for SQLite SELECTs; use `numRowsAffected()` for writes.
- `lastInsertId()` truncates silently above 2^53.
- `close()` calls `removeDatabase()` — irreversible.

## Completed work

See git history. Highlights: TUI module (`Screen`, cell buffer + ANSI
emitter, `Item`/`Label`, Yoga flexbox, `Input`/`Button`/focus, diff-based
rendering, SIGWINCH resize, widgets `List`/`Progress`/`Spinner`/`Table`/
`ScrollView`/`Canvas`/`TextEdit`/`Repeater`, `InlineRegion`). Qt async
bindings (Process/TcpSocket/TcpServer/UdpSocket/FileSystemWatcher/
NetworkAccessManager/DBusInterface) for declarative QML. TUI polish
(`Stack`, `Checkbox`, borders, mouse support, hardware cursor, directional
focus navigation). Standalone `Tui` QML plugin extraction (`qoreml` host).
Floating overlays (`Popup`). Theming / skins (Theme roles, glyph presets,
Model B skinning, sub-cell precision, synthetic cursor).

## Open topics

Ideas and explorations — see `plans/` for details. No version assignment.

Each entry: status + pointer + rules that bind new code. Full findings, test
lists and history live in the pointed plan's "Status record" section.

- **WUI local home** — `plans/wui-local-home.md`: device-hosted home, offline
  `import Device` (`QOREJS_DEVICE_CACHE`) and the WASM host (`build-wasm/`,
  `wui-wasm.html?app=remote&ws=host:port`, IDBFS offline start) LANDED
  (2026-10-12), plus token pairing and the device-served wss first cut
  (`--web-root build-wasm/web` over TLS; own page logs in for a cookie).
  Open: §6 discovery + later cert paths, BLE (spike 3). Rules: wasm
  code is `EMSCRIPTEN`/`Q_OS_WASM`-guarded, desktop untouched; no handshake
  headers from a browser WebSocket (`QOREJS_REMOTE_TOKEN` can't work from
  wasm — `QOREJS_ALLOW_ORIGIN` is the gate); an allow-listed foreign browser
  may skip the cookie and identify by `hello` (`installAuth` `helloIdentifies`
  — state seam ONLY, never a host without `hello`); the wasm page's token
  lives in localStorage per endpoint, page `?env.` knobs are `QOREJS_*`
  only, never tokens; `QT_WASM_EXTRA_EXPORTED_METHODS` is ONE comma string.
  Smoke: `QOREJS_WEB_SMOKE=1 tests/tui/test-wasm-offline-start.sh`.
- **WUI native client** — `plans/wui-native-client.md`: IDEA (2026-10-07).
  Render the Wui vocabulary without a browser — one native patcher + native
  element implementations, two transports: remote client (full Qt-enabled,
  ws frames from `--serve-web`/`--serve-state`, the `--remote-ui` analogue
  for the WUI seam) and local host (`app.qml` under a local engine, Wui =
  native items; wui-local-home §7 step 3). Prerequisite either way: a written
  vocabulary spec (elements/props/events/patches) as the contract, independent
  of the web client's implementation. Write-once for `Element.styles`/
  `Element.scripts` via a spec'd client profile: a restricted CSS profile
  (flat declarations over the vocabulary's prop surface) and ONE portable
  client library (patcher as plain JS over a pluggable element backend —
  browser backend = DOM, native backend = QML items) running under browser JS
  and V4 alike. First host candidate: Tui (reuses `lib/tui`, SSH story,
  smallest parity surface). Rules (once work starts): the spec is the single
  description of a prop — no web/native duplication; the client library is
  one codebase, browser and native backends change together; the V4 language
  floor (no `async`/`await`, no object spread) binds only documents wanting
  native parity — browser-only apps are free; the serve-web host's check is
  advisory (`QOREJS_WUI_FLOOR=off`); write-back flush-before-event and
  per-viewer modality routing hold in every host.

- **`Qore.Bluetooth`** — `plans/bluetooth.md`: BLE central v1 LANDED
  (2026-09-07). Scan tier validated live; **GATT tier NOT validated on
  hardware** — test read/write/notify on a board before trusting it. Rules:
  value-type signal args (`QBluetoothDeviceInfo`, `QLowEnergyCharacteristic`)
  can't cross to JS — re-emit with a cached QObject handle (`===`-stable),
  refreshed before each emit; return nested `QByteArray`s as hex strings.
  Deferred: pairing (BlueZ `Agent1` over `DBusConnection`), peripheral role.
- **D-Bus service export** — `plans/done/dbus-export.md`: LANDED (2026-09-06).
  `DBusConnection.exportObject` over `QDBusVirtualObject`. Rules: you must answer
  `Introspect` yourself; never `setParent()` in a `QQmlListProperty` append
  callback (runs mid-creation); pass `this` as the list's `data`.
- **RTT terminal + `rtt` CLI** — `plans/done/rtt-terminal.md`, `plans/rtt-cli.md`:
  DONE (2026-08). `Qore.JLink` `RttSession` (native J-Link or TCP),
  `Terminal` widget + `VtParser`, `examples/rtt-cli.js`. Rules:
  `libjlinkarm.so` is dlopen'd, never linked; resolve symbols per-symbol across
  `JLINK_`/`JLINKARM_`; a modal that `.connect`s to longer-lived senders must
  disconnect in `Component.onDestruction`; an `InlineRegion` root child needs
  `Tui.fillHeight`. Open device-side question: dropped chars in `ft_pb_dump`.
- **Remote QML/TUI** — `plans/tui-remote.md`, `plans/remote-authz.md`: screen
  seam (`--serve`/`--remote-ui`) and state seam (`--serve-state`/
  `--remote-state`) LANDED incl. multi-client, TLS, auth, per-peer authz, log
  channel, source serving. Rules: a binding that retains the tracker must
  `GcPin` its wrapper (`lib/qore-core/gc-pin.h`); `_`-prefixed device members
  are private; principal lookups go through null-prototype table +
  `shared.lookupPrincipal`; multi-client tests assert only peer-LOCAL
  invariants; the connect-time dump lands AFTER `Component.onCompleted`
  (bindings fine, imperative reads not). Deferred: finer-than-role authz,
  thread-per-connection.
- **Terminal abstraction** — `plans/tui-terminal-abstraction.md`: slices A–B,
  §5, §5.2, §6, §7.1, §7.3 (`Session`), §7.4 LANDED. `QOREJS_TTY=buffer` +
  `Screen.ttySendInput`/`ttyResize`/`ttyCapturedOutput` pilot a TUI headless.
  Remaining: thread-per-connection, `TuiTerminalConfig` cleanups.
- **Interactive hosting** — `plans/done/interactive-hosting.md`: A–C LANDED (REPL,
  embed, per-connection `Session` socket REPL) and telnet IAC transport
  (`TelnetTty`; `AutoTty` default picks telnet vs §7.1 stream per peer on one
  `tcp://` port) LANDED. Rule: any reader of a served `ttyDevice` must connect
  before the document loads (between `JsSession`'s log brackets). Remaining:
  thread-per-connection.
- **TUI from the REPL** — `plans/done/tui-from-repl.md`: LANDED (2026-07-28). `tui`
  global (only under TTY `-i`), `InlineRegion.fullscreen`. Rules: dynamically
  created items need `TuiItem::adopt()` + `grantInitialFocus()`
  (`createObject(parent)` only sets the QObject parent). Shared modal mechanics
  in `lib/modal-host.js`. Nested modals refused.
- **Hierarchical CLI** — `plans/hierarchical-cli.md`, `plans/done/cli-wui.md`:
  `lib/cli.js` + line/Tui/view/web (`CliWeb`) front-ends LANDED. Rules: web
  view calls `core.exec` only, never `dispatch`; write controls under
  `readOnly` are never CREATED (absent, not hidden).
- **WUI** — `plans/wui.md`, docs `docs/wui/`: rung 0, rung 1, rung 2 (hooks,
  adopt-and-patch resume, SSR first paint), module assets (`Element.styles`
  + `Element.scripts`, `/_qore/mod/` for qrc AND on-disk modules), plus the
  dashboard "real app" slices — `Dialog` + `showModal()`/`close()` (§9.15a)
  and `Router { perViewer: true }` per-viewer navigation under `--broadcast`
  (§9.18a) — LANDED; open rows now only 9.11/9.12 leans.
  Rules: every host refuses a foreign `Origin`; a page request gets document content
  only by a trusted Host (`shared.trustedHost` — DNS rebinding) and only for a
  navigation, within the SSR budget (4 unclaimed per peer, half the engine cap
  in all — wui.md §11.11); `Repeater.model`
  is a `QJSValue` (identity); flush all pending write-backs before any event;
  server HTML is first paint only — hydration re-applies every prop from the
  embedded frames; modality is a per-viewer action — no `open` prop, the modal
  frame routes to the acting peer; under perViewer the registry is the
  document's, each peer's stream a projection (a node's rm reaches whoever
  HAD it, an mv's index is per peer, nav is never rebroadcast, a nested Route
  is document-routed). Thread-per-connection measured and parked (§9.6a:
  load is cheap; only a synchronous handler stalls — cure it with a `Worker`).
- **QML logging** — `plans/qml-logging.md`, `docs/qorejs/14-logging.md`: `Log`
  plugin, `LogView`, `Qore.LogNet`, callback/inject, origin tracking LANDED.
  Rule: fullscreen apps call `Log.muteChain(true)`.
- **V4 quirks audit** — `plans/v4-quirks.md`: sweep DONE (2026-07). Standing:
  re-probe on every Qt bump, especially #2.
- **Scaling** — `plans/tui-scaling.md`.
- **Styled text** — `plans/done/tui-styled-text.md`: **DONE.** Per-character
  style runs: Layer 1 (`Label.spans`, `List.highlightRanges`,
  `TuiPainter::styledText`) + Layer 2 (`Label.markup` compiles BBCode
  `[b][dim][i][u][rev]`/`[fg=#RRGGBB]`/`[/]` to `text`+`spans` on assignment;
  the TuiQml default skin reads those host props unchanged). Spans also apply
  under `wrap: true` (offsets index the whole text, rebased per wrapped line).
- **Scroll widgets sharing a bounded axis** — `plans/done/tui-scroll-fill.md`:
  **DONE (2026-06-30).** `fillHeight`/`fillWidth` scroll widgets share the
  bounded axis with siblings (header/body/footer) via **axis-aware measure**
  (`tui::scrollMeasureSize` in `tui-item.h`: report 0 on the flex-fill axis,
  natural clamped size on the other) — NOT by dropping the measure func, which
  would reintroduce the 0-size first frame. Covered by
  `tests/tui/test-tui-fill-share*.sh`.
- **Additional widgets** — `plans/tui-additional-widgets.md`. Milestone 1
  (wrapping `Label`, `RadioButton`/`RadioSet`, `SelectionList`) + `Tree` DONE.
- **LSP** — `plans/tui-lsp.md`.
- **Additional JS bindings** — `plans/done/js-additional-bindings.md`: **DONE.**
  Roadmap delivered: host-portable `Sys`/`Crypto`/`Bytes`/`Fs`/`Mime`/`QLocale`/
  `QDataStream`/`QXmlStream`/`QElapsedTimer` singletons + globals; DNS/interfaces
  + `QSerialPort` + TLS (#14) in the modular `Qore.*` plugins; `QCommandLineParser`
  CLI parsing (off the numbered list). Only **#17 Modbus/CAN (Qt SerialBus)**
  remains — explicitly opt-in, deferred (industrial/automation, lower frequency).
- **Modular bindings** — `plans/done/qt-bindings-modular.md`: **DONE.** Network/Sql/
  DBus (joining Serial) are dlopen'd `Qore.*` plugins
  (`require('qore:network')` / `import Qore.Network`), so the binary links only
  Core+Qml and an image ships only the Qt libs it uses (`QOREJS_BUILD_*` /
  `BR2_PACKAGE_QOREJS_*` gate each). Reverses the no-dlopen-modules rule for
  first-party plugins.
- **Hard exit** — `plans/done/hard-exit.md`: **DONE.** qorejs `exit()` is
  deferred (quirk #7), so code after `exit()`/`QCommandLineParser.process()`
  used to leak (`--help` printed help then ran the script body). `process()`
  (and `showHelp`/`showVersion`) now throw a sentinel error recognized at the
  `engine.evaluate` boundary (`reportIfError`, `lib/qore-runtime/runner.cpp`),
  making them terminal in JS mode — `main()` returns the carried code without
  entering the event loop. JS-mode-only (QML swallows `onCompleted` throws, out
  of scope); `exit()` itself stays deferred (timer/signal/REPL callers expect a
  request, not an abort). A user-facing `exit.hard(code)` is deferred until a
  script asks for it.
