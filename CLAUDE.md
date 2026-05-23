# dosjs — Qt6 JavaScript & QML runtime for embedded Linux scripting

A standalone `#!/usr/bin/env dosjs` interpreter built on Qt6 `QQmlEngine` (V4),
intended as a Python-replacement for system scripting on Buildroot-based
embedded targets (primarily dOs on RPi CM3+/CM4S). Zero marginal footprint on
systems already shipping Qt6 QML.

Runs **both** `.js` and `.qml` files from a single binary, with one shared
binding registry, opening a path to declarative scripting and a future
QML-based TUI (no QtQuick, custom item tree).

## Design principle

**The JS API surface is Qt's API surface.** Scripts use `new QFile(path)`,
`new QProcess()`, `QSysInfo.kernelVersion()`, signals via `.connect()`, etc.
Qt's documentation IS the dosjs scripting manual. No Python/Node-style
re-naming layer. The runtime adds only what JS/QML genuinely lacks
(`argv`, `__filename`, `exit`, `require`, `setTimeout`, `signalToPromise`).

## Scope

**In (v0.1)**: ECMAScript via `QQmlEngine`; event-loop integration; CommonJS
`require()`; timers; `console`; `exit`; `argv`; `signalToPromise`. Exposed
Qt classes from `QtCore` covering files, processes, timers, sys info, regex,
datetime, URLs. Basic `.qml` script mode (load a root `QtObject` whose
`Component.onCompleted` runs the script).

**Later**: more `QtCore`; `QtNetwork` (sockets, NAM, HTTP); `QtDBus`;
libgpiod wrapper class; SIGTERM/SIGINT routing; REPL; ES modules; worker
engines via QThread; **TUI module** (`Tui` import, custom item tree,
terminal backend — see roadmap).

**Out**: sandboxing, plugin/dlopen-based modules, JIT tuning, npm interop,
TypeScript, `QQmlApplicationEngine` (deliberate — keep startup minimal, no
QtQuick).

## Architecture decisions (fixed)

- **Language**: C++20.
- **Build**: CMake ≥ 3.21.
- **Qt**: 6.5+ (`Core` + `Qml`; later `Network`, `DBus`). NOT `QtQuick`.
  Developed against 6.8 — V4 quirks below were observed on that build.
- **License**: MIT.
- **Engine**: `QQmlEngine` (NOT `QJSEngine` — for free `Qt` namespace,
  `qmlRegisterType` for future declarative types, property bindings; NOT
  `QQmlApplicationEngine` — too heavy, pulls QtQuick assumptions).
- **Class exposure (v0.1)**: `engine.globalObject().setProperty("QFoo",
  engine.newQMetaObject(&JsFoo::staticMetaObject))` for every exposed Qt
  class. Wrappers add `Q_INVOKABLE` constructors that stock Qt classes
  lack. One wrapper per pair of files under `src/qt_bindings/`.
- **Future declarative types** (TUI etc.): registered via
  `qmlRegisterType<T>("Tui", 1, 0, "Foo")` so they're usable as
  `Foo { ... }` in QML. v0.1 bindings do NOT need this — `QFile`,
  `QProcess` etc. aren't useful declaratively.
- **Event loop**: `QCoreApplication::exec()` always runs. Scripts exit via
  explicit `exit(code)`, or auto-quit when top-level finishes AND
  `EventTracker`'s async refcount is zero. Each binding wrapper increments
  the tracker while a signal-promise or long-running op is pending.
- **Promise/await**: top-level `signalToPromise(obj, "signalName")`
  returns a Promise that resolves with the signal's arguments. Built on
  `QJSEngine::newPromise` + a one-shot `QObject::connect`.
- **Error model**: argument validation in wrappers calls
  `engine.throwError(QJSValue::TypeError, msg)`. Top-level uncaught
  exceptions print stack to stderr and exit 1.
- **Threading**: single engine, single thread in v0.1.
- **Module loader**: CommonJS `require(path)`. Resolution: relative to
  caller, then `DOSJS_PATH` (colon-separated), then `/usr/lib/dosjs/js`.
  `.js` and `.json` only. Cache by realpath. (`Qt.include()` also available
  for QML-style synchronous JS include, but `require` is the standard.)
- **Binary data**: prefer `QByteArray` (returned/accepted by Qt classes).
  Provide `.toString()` and `.toBase64()` on it via the wrapper.
  Interop with JS `ArrayBuffer` is automatic where Qt6 supports it.

## Free from `QQmlEngine` (don't re-implement)

QML's built-in `Qt` namespace is available in every JS context the engine
evaluates. Don't shadow it; use it.

```js
Qt.formatDateTime(new Date(), "yyyy-MM-dd hh:mm:ss")
Qt.callLater(() => doThing())          // microtask-ish defer
Qt.binding(() => a + b)                 // property binding factory
Qt.md5(str), Qt.btoa, Qt.atob
Qt.application.arguments                // alternative to argv
Qt.platform.os                          // "linux", etc.
Qt.locale()                             // QLocale
Qt.include("./helper.js")               // synchronous JS include
Qt.quit()                               // app.quit equivalent
console.log/info/warn/error/debug       // installed by default
```

Also free: property bindings on QObject properties propagate correctly
(unlike raw `QJSEngine` where this is half-working).

## Three script modes

```
dosjs <script.js> [script-args...]   # JS mode: evaluate script in engine
dosjs <script.qml> [script-args...]  # QML mode: QQmlComponent load + run
dosjs <script.mjs> [script-args...]  # ESM mode: engine.importModule()
dosjs -e '<code>'                    # eval one-liner (JS)
dosjs --version
dosjs --help
```

**ESM mode**: `.mjs` extension. Loaded via `QJSEngine::importModule()`. Native
`import`/`export` syntax. From any mode (JS, QML, .mjs), the
`importModule(path)` global dynamically loads a `.mjs` or `.js` module and
returns the namespace object. Resolution mirrors `require()` (relative to
caller, `DOSJS_PATH`, `/usr/lib/dosjs/js`), tries `.mjs` then `.js`,
canonical-path cached.

**JS mode**: read file, strip `#!` line, `engine.evaluate()`. Same as a
classic interpreter.

**QML mode**: detected by extension. Load via `QQmlComponent`, create root
object. The root is typically a `QtObject` (no QtQuick dep) with a
`Component.onCompleted` handler:

```qml
// script.qml — equivalent to a JS script
import QtQml 2.15

QtObject {
    Component.onCompleted: {
        console.log("hello from QML mode")
        const f = new QFile("/proc/cpuinfo")
        f.open(QIODevice.ReadOnly | QIODevice.Text)
        console.log(f.readAll().toString())
        f.close()
        exit(0)
    }
}
```

QML mode pays off when the script wants declarative state, timers as
elements, future TUI types, or property bindings between QObjects. For
pure imperative scripting, JS mode is shorter.

Both modes share the same engine instance and the same binding globals,
so `new QFile(...)` works identically in either.

## Repo layout

```
dosjs/
├── CMakeLists.txt
├── CLAUDE.md
├── README.md
├── LICENSE
├── src/
│   ├── main.cpp                # arg parsing, dispatch js vs qml
│   ├── runner.{cpp,h}          # script load, shebang strip, evaluate
│   ├── qml_runner.{cpp,h}      # QQmlComponent-based .qml loader
│   ├── engine_setup.{cpp,h}    # builds QQmlEngine, wires everything
│   ├── event_tracker.{cpp,h}   # async refcount → auto-quit
│   ├── promise.{cpp,h}         # signalToPromise + PromiseHelper
│   ├── require.{cpp,h}         # CommonJS loader
│   ├── timers.{cpp,h}          # setTimeout/Interval/clear*
│   ├── exit.{cpp,h}            # exit() global
│   └── qt_bindings/
│       ├── js_file.{cpp,h}
│       ├── js_dir.{cpp,h}
│       ├── js_file_info.{cpp,h}
│       ├── js_io_device.{cpp,h}        # for the flag enums
│       ├── js_file_system_watcher.{cpp,h}
│       ├── js_process.{cpp,h}
│       ├── js_timer.{cpp,h}
│       ├── js_sys_info.{cpp,h}         # static-only, exposed as namespace
│       ├── js_url.{cpp,h}
│       ├── js_date_time.{cpp,h}
│       ├── js_regular_expression.{cpp,h}
│       └── register_all.{cpp,h}        # single source of truth
├── examples/
│   ├── hello.js
│   ├── hello.qml
│   └── ... (21 JS + 3 QML examples)
├── lib/
│   └── test.js                 # CommonJS test framework module
├── plans/
│   ├── tui.md                  # v0.7 TUI module — design study & plan
│   └── database.md             # v0.6 QtSql / SQLite module — design & plan
├── tests/
│   ├── run_tests.sh
│   ├── test_examples.js         # subprocess tests for all examples
│   ├── test_qfile.js
│   ├── test_qprocess.js
│   └── ... (16 JS + 4 QML + 2 SH tests)
└── buildroot/
    └── package/dosjs/
        ├── Config.in
        ├── dosjs.mk
        └── dosjs.hash
```

## Wrapper class pattern

For every Qt class exposed, a wrapper of this shape:

```cpp
// js_file.h
#pragma once
#include <QFile>

class JsFile : public QFile {
    Q_OBJECT
public:
    Q_INVOKABLE JsFile() = default;
    Q_INVOKABLE explicit JsFile(const QString& path) : QFile(path) {}
};
```

```cpp
// register_all.cpp (excerpt)
void registerQtBindings(QQmlEngine& e) {
    auto g = e.globalObject();
    g.setProperty("QFile",        e.newQMetaObject(&JsFile::staticMetaObject));
    g.setProperty("QDir",         e.newQMetaObject(&JsDir::staticMetaObject));
    g.setProperty("QProcess",     e.newQMetaObject(&JsProcess::staticMetaObject));
    g.setProperty("QFileInfo",    e.newQMetaObject(&JsFileInfo::staticMetaObject));
    g.setProperty("QIODevice",    e.newQMetaObject(&JsIoDevice::staticMetaObject));
    g.setProperty("QFileSystemWatcher",
                  e.newQMetaObject(&JsFileSystemWatcher::staticMetaObject));
    g.setProperty("QTimer",       e.newQMetaObject(&JsTimer::staticMetaObject));
    g.setProperty("QSysInfo",     e.newQObject(new JsSysInfo()));
    g.setProperty("QUrl",         e.newQMetaObject(&JsUrl::staticMetaObject));
    g.setProperty("QDateTime",    e.newQMetaObject(&JsDateTime::staticMetaObject));
    g.setProperty("QRegularExpression",
                  e.newQMetaObject(&JsRegularExpression::staticMetaObject));
    // ... enums come along automatically (e.g. QIODevice.ReadOnly works)
}
```

For value-type classes (`QDir`, `QFileInfo`, `QUrl`, `QDateTime`,
`QRegularExpression`) that are not QObjects: make the wrapper a **`QObject`
subclass with a member** of the value type, and forward calls. Do NOT use
`Q_GADGET` — gadget instances returned from `Q_INVOKABLE` have value
semantics and mutations (e.g. `setFile()`, `cd()`) do not persist on the
JS-side object. `QObject` wrappers give stable identity and work correctly.
See `js_dir.h` and `js_file_info.h` for the pattern.

For static-utility classes like `QSysInfo` — `QSysInfo` is NOT a QObject,
so it has no `staticMetaObject`. Create a thin `QObject` wrapper that
forwards the static methods as `Q_INVOKABLE`, then register as a singleton
via `engine.newQObject(new JsSysInfo())` (not `newQMetaObject`). This lets
scripts call `QSysInfo.machineHostName()` directly without `new`.

For enums in non-QObject namespaces (`Qt::CaseSensitivity` etc.) — use
`Q_NAMESPACE` + `Q_ENUM_NS` in a tiny header and register its meta object.
Note that `Qt.*` enums are already partly exposed by QML's runtime, so
check before duplicating.

## Exposed surface (through v0.6)

### Qt classes (via wrappers, registered as JS globals)
- `QFile`, `QDir` (+ `removeRecursively()`), `QFileInfo`, `QIODevice`, `QFileSystemWatcher`
- `QProcess`
- `QTimer`
- `QSysInfo` (singleton via `JsSysInfo` wrapper — `QSysInfo.foo()` without `new`)
- `QUrl`
- `QDateTime`
- `QRegularExpression`
- `QTcpSocket`
- `QUdpSocket`
- `QNetworkRequest`
- `QNetworkReply` (enum-only — error constants)
- `QNetworkAccessManager`
- `QDBusInterface` (`JsDBusInterface`, composition-based — see quirk #18)
- `GpioChip` (`JsGpioChip`) — libgpiod 2.x chip wrapper
- `GpioLine` (`JsGpioLine`, not directly constructible — returned by GpioChip methods)
- `QSettings` (`JsSettings`) — persistent INI/native settings; `new QSettings()` or `new QSettings(path, QSettings.IniFormat)`
- `QStandardPaths` (singleton) — `QStandardPaths.writableLocation(QStandardPaths.HomeLocation)` etc. Enums are copied directly onto the singleton object (see `register_all.cpp::copyEnumsToJsValue`).
- `QTextStream` (`JsTextStream`) — text I/O over a QIODevice; takes `QObject*` in ctor (V4 quirk #12). `ts.write(str)`, `ts.readLine()`, `ts.readAll()`.
- `QCryptographicHash` (`JsCryptographicHash`) — incremental `addData` + `result()`/`resultHex()`; one-shot `QCryptographicHash.hash(data, algo)` and `QCryptographicHash.hashHex(data, algo)` are installed as JS properties by `register_all.cpp` (V4 static Q_INVOKABLE through `newQMetaObject()` is unreliable).
- `QTemporaryFile` (`JsTemporaryFile`) — auto-deleted temp file; subclasses QFile shape.
- `QTemporaryDir` (`JsTemporaryDir`) — auto-deleted temp directory.
- `QStorageInfo` (`JsStorageInfo`) — disk / volume info. `new QStorageInfo("/")`. List all mounts: `var n = si.mountedVolumesCount(); si.mountedVolume(i)`.
- `QSaveFile` (`JsSaveFile`) — atomic file write: `open(WriteOnly)` + `write()` + `commit()` or `cancelWriting()`.
- `QSqlDatabase` (`JsSqlDatabase`) — SQL connection. `new QSqlDatabase("QSQLITE")` (auto-named) or `new QSqlDatabase("QSQLITE", "name")`; `QSqlDatabase.addDatabase(driver, name?)` shim equivalent. `setDatabaseName(path)`, `open()`, `close()` (closes AND `removeDatabase()` — irreversible), `isOpen()`, `transaction()/commit()/rollback()`, `lastError()` → plain JS object. Statics: `QSqlDatabase.drivers()`, `QSqlDatabase.isDriverAvailable(name)`.
- `QSqlQuery` (`JsSqlQuery`) — SQL query, parented to its `QSqlDatabase`. `exec(sql?)`, `prepare(sql)`, `bindValue(":name" or i, value)`, `addBindValue([...])` + `execBatch()`, iteration via `next()/first()/last()/previous()/seek(i)`, `value(i|name)`, `record()` (plain JS object), `size()`/`numRowsAffected()`/`lastInsertId()`, `lastError()`. BLOB ↔ ArrayBuffer round-trip via V4 auto-conversion. NULL ↔ `null`. SQLite returns DATETIME columns as strings (scripts re-hydrate with `new Date(str)`).
- `Worker` (`JsWorker`) — runs a script (`.js` or `.mjs`) on a separate thread with its own `QQmlEngine`. `new Worker(path)`. API: `w.postMessage(data)`, `w.onmessage = function(args){ var d = args[0]; ... }`, `w.terminate()`. Cross-thread messages are JSON-serialized via the engine's `JSON.stringify` / `JSON.parse`. Non-serializable payloads (functions, cycles, `undefined`) on the main side raise a TypeError from `postMessage`. Worker scripts get a `postMessage(data)` global and assign `onmessage` the same way. Each worker has the full binding surface (QFile, QProcess, etc.) — bindings store `EventTracker*` as `thread_local` so worker auto-quit works independently. The worker runs a real `QEventLoop` (not a poll loop); auto-quit on the worker's tracker exits the loop via a `setQuitFn` callback. The `JsWorker` object itself retains the host engine's tracker while running so the main script doesn't auto-quit out from under pending workers.

### Runtime globals (added by dosjs on top of QQmlEngine's built-ins)
```js
argv                                    // string[] of script args
__filename, __dirname                   // strings, per-script
exit(code = 0)                          // QCoreApplication::exit
require(path)                           // CommonJS loader
setTimeout(fn, ms, ...args)  → handle
setInterval(fn, ms, ...args) → handle
clearTimeout(handle); clearInterval(handle)
signalToPromise(obj, signalName) → Promise<args>
onSignal(sigName, callback)             // POSIX signal handler (SIGTERM/SIGINT/SIGHUP/SIGUSR1/SIGUSR2)
importModule(path) → namespace          // dynamic ES module load (any mode)
```

`console`, `Qt.*`, property bindings: from QQmlEngine (do not duplicate).

## Idiomatic examples

### `tests/test_qprocess.js`
```js
#!/usr/bin/env dosjs
// V4 quirks (see "V4 quirks worth knowing"):
//   - no top-level `await`; use .then() chains.
//   - signal handlers see only args[0]; read other fields off the QObject.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

let p = new QProcess();
p.start("/bin/sh", ["-c", "echo hi; echo err 1>&2; exit 3"]);
signalToPromise(p, "finished").then(function () {
    assert(p.exitCode()   === 3,                              "exit code");
    assert(p.exitStatus() === QProcess.NormalExit,            "normal exit");
    assert(p.readAllStandardOutput().toString() === "hi\n",   "stdout");
    assert(p.readAllStandardError().toString()  === "err\n",  "stderr");
    exit(0);
});
```

### `examples/hello.qml`
```qml
#!/usr/bin/env dosjs
import QtQml 2.15

QtObject {
    property string greeting: "hello, dosjs (QML mode)"
    Component.onCompleted: {
        console.log(greeting)
        console.log("running on:", Qt.platform.os, QSysInfo.machineHostName())
        exit(0)
    }
}
```

## Conventions

- **C++ style**: 4-space indent, Qt naming (`camelCaseMethods`, `m_` for
  members). No exceptions — surface failures via `engine.throwError` or
  rejected promises.
- **Wrappers stay thin**: `Q_INVOKABLE` constructors and (where needed)
  `Q_INVOKABLE` re-exposure of non-invokable methods. Wrapper > ~30 lines
  means something is off.
- **One Qt class per pair of files** under `src/qt_bindings/`.
- **`register_all.cpp` is the single source of truth** for what's exposed.
  No scattered registrations.
- **Don't shadow `Qt.*`** — `Qt.formatDateTime`, `Qt.callLater`,
  `Qt.binding`, `Qt.md5`, etc. are free and idiomatic. Use them.
- **Don't shadow `console`** — installed by QML's engine.
- **No QtQuick** — link only `Qt6::Core` and `Qt6::Qml`. Verify with `ldd`
  in CI.
- **JS prelude shipped as Qt resource** if needed for sugar that's easier
  in JS than C++ (compile via `qt_add_resources`, evaluate at engine init).

## Build

### Dev (Debian Trixie workstation)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
./build/dosjs examples/hello.js
./build/dosjs examples/hello.qml
```

### Buildroot (cross for dOs)
`buildroot/package/dosjs/` is a BR2_EXTERNAL package using `cmake-package`
infra. Depends on `qt6base` + `qt6declarative`. `LOCAL` site method
during development pointed at the working tree; HTTP/git for releases.
Install only `/usr/bin/dosjs`. Strip in release builds.

## Testing

`tests/run_tests.sh` iterates `test_*.js` and `test_*.qml`, runs each via
`./build/dosjs`, expects exit 0.

### Test framework

`lib/test.js` is a CommonJS module providing structured tests:

```js
var t = require("../lib/test");
t.run("name", function () {
    t.ok(condition, "message");
    t.equal(actual, expected, "message");
    t.notEqual(actual, expected, "message");
    t.throws(function () { throw new Error(); }, "message");
    t.match("string", /regex/, "message");
});
t.summary();  // prints results, exits 0 or 1
```

Assertions throw on failure. `run()` catches per-group so one failing
group doesn't prevent others from running. `summary()` prints pass/fail
counts and calls `exit()`. Tests using the framework: `test_qsysinfo.js`,
`test_qurl.js`.

Tests with async callbacks (signal chains, timers) still use the plain
`function assert(c,m){...}` pattern — the framework's `run()` wrapper
is synchronous-only.

### Example tests

`tests/test_examples.js` runs each example as a subprocess via `QProcess`
+ `signalToPromise`, verifies exit codes and stdout content. This is
dog-fooding: dosjs testing dosjs using its own bindings. The long-running
`watch-dir.js` example is excluded (it runs 30 s by design).

## v0.1 acceptance criteria

1. `dosjs examples/hello.js` prints `hello, dosjs` and exits 0.
2. `dosjs examples/hello.qml` prints its greeting and exits 0.
3. `#!/usr/bin/env dosjs` shebang scripts run directly (both `.js` and
   `.qml`).
4. `dosjs -e 'console.log(QSysInfo.machineHostName())'` prints hostname.
5. `dosjs -e 'console.log(Qt.formatDateTime(new Date(), "yyyy-MM-dd"))'`
   works (verifies `Qt.*` is live).
6. `new QFile(p)` / `open` / `readAll` / `close` round-trips a file from
   both JS and QML mode.
7. `new QProcess()` + `await signalToPromise(p, "finished")` works as
   shown in `test_qprocess.js`.
8. `new QFileSystemWatcher()` fires `.directoryChanged` on real changes.
9. `setTimeout(() => exit(0), 100)` exits cleanly after ~100ms.
10. `require('./helper.js')` resolves relative to the caller; cache works.
11. Auto-quit: a script with no pending async and no explicit `exit()`
    returns 0 after top-level finishes.
12. `QIODevice.ReadOnly` and similar enum constants are accessible without
    extra wiring.
13. Stripped release binary < 500 KB (excluding shared Qt libs).
14. `ldd build/dosjs` shows only `libQt6Core` and `libQt6Qml` from Qt — no
    `libQt6Quick`, no `libQt6Gui`.

## Roadmap (informative)

- **v0.2**: `QTcpSocket`, `QUdpSocket`, `QNetworkAccessManager`,
  `QNetworkRequest`, `QNetworkReply`; SIGTERM/SIGINT via `QSocketNotifier`
  on a self-pipe exposed as `onSignal("SIGTERM", fn)`. **Complete.**
- **v0.3**: `QDBusInterface`, `QDBusConnection`; libgpiod wrapper class
  `Gpio` (chip + line objects, edge events as signals). **Complete.**
- **v0.4**: `QSettings`, `QStandardPaths`, `QTextStream`, `QCryptographicHash`,
  `QTemporaryFile`, `QTemporaryDir`, `QStorageInfo`, `QSaveFile`. **Complete.**
- **v0.5**: ES modules (`.mjs` main scripts via `QJSEngine::importModule`,
  plus `importModule()` dynamic-load global); `Worker` class wrapping a
  QThread + own `QQmlEngine`. **Complete.**
- **v0.6 — Database module** (**Complete**): `QtSql` integration exposing
  `QSqlDatabase` and `QSqlQuery` to scripts. Primary target: SQLite (bundled
  driver). Plan in `plans/database.md`.
  - `QSqlDatabase` — open/close, driver selection, auto-named connections,
    transactions (`transaction()`/`commit()`/`rollback()`).
  - `QSqlQuery` — prepare/bindValue (named `:x` and positional `?`),
    exec/execBatch, iteration (`next()`/`seek()`), `value(i|name)`,
    `record()` (plain JS object), `lastInsertId()`, `numRowsAffected()`.
  - `QSqlError` and `QSqlRecord` exposed as plain JS objects (value types,
    no wrapper class needed).
  - Static helpers `QSqlDatabase.drivers()` and `QSqlDatabase.isDriverAvailable()`
    installed as JS shims on the constructor object.
  - ArrayBuffer ↔ QByteArray BLOB round-trip confirmed working via the
    existing V4 marshalling — no custom conversion code required (see
    `tests/test_arraybuffer_variant.js`).
- **v0.7 — TUI module**: declarative terminal UI via QML, no QtQuick.
  Detailed plan in `plans/tui.md` (framework comparison, catalog
  rationale, architectural recommendation, open questions).
  - C++ types registered via `qmlRegisterType<T>("Tui", 1, 0, "Foo")`:
    `Screen` (root, owns the terminal in raw mode), layout types
    (`Hbox`, `Vbox`, `Stack`, `SimpleGrid`, `ScrollView`), widgets
    (`Label` with wrap, `Button`, `Checkbox`, `Input`, `List`,
    `Progress`, `Spinner`). `Table`, `Tree`, multi-select list, and
    real CSS-Grid layout are deferred past v0.7 — see plan §3.5 for
    why this catalog and not the original one.
  - Layout via vendored Yoga (Facebook's flexbox engine) — don't
    invent. Borders/titles are properties on containers, not a
    separate widget (QML idiom).
  - Backend writes to stdout via ANSI escape sequences (hand-rolled —
    avoid ncurses dependency); cell-buffer front/back diff for minimal
    updates; SIGWINCH for resize. Render coalesced via 0-ms
    `QTimer::singleShot` on first invalidation per event-loop tick.
  - Input: stdin in raw mode via `QSocketNotifier`, key parser, dispatch
    to focused element through signals. Mouse deferred to v0.7.1.
  - Property bindings work end-to-end: `Label { text: "n=" + counter }`
    re-renders the label when `counter` changes.
  - Invoked as `dosjs ui.qml` where `ui.qml` has `import Tui 1.0` and a
    `Screen` root — no `--tui` flag (the document is self-describing).
  - Crash-safe terminal restore is the single most important property:
    raw-mode + alt-screen restored on destructor, atexit, AND fatal
    message handler.
- **v0.8**: Optional integration with dOs HMI process — shared Q_GADGET
  headers consumed by both binaries so types flow across the IPC boundary
  unchanged.

## First-task suggestion for Claude Code

1. Scaffold the repo layout above with stub files.
2. Implement `main.cpp`, `runner` (JS mode), `engine_setup`, plus `exit`,
   `argv`. Get `hello.js` working using QML-provided `console`.
3. Add `qml_runner` (`.qml` mode via `QQmlComponent`). Get `hello.qml`
   working.
4. Add `EventTracker`, `timers`, auto-quit logic.
5. Add `signalToPromise` (C++ side; expose as global function).
6. Add the first wrapper: `JsFile` + `JsIoDevice`. Register both. Test
   reading `/proc/cpuinfo` from both `.js` and `.qml`.
7. Add `JsProcess`. Write `test_qprocess.js` matching the example above.
8. Add `JsDir`, `JsFileInfo`, `JsFileSystemWatcher`.
9. Add `QSysInfo` exposure (requires `JsSysInfo` wrapper — not a QObject).
10. Add `require()`.
11. Round out remaining v0.1 classes (`JsTimer`, `JsUrl`, `JsDateTime`,
    `JsRegularExpression`).
12. Buildroot package last.

Stop for review after step 5 — engine setup, dual-mode dispatch,
`EventTracker`, and the promise helper set the patterns everything else
copies.

## Current status

Steps 1–12 are complete. v0.1–v0.5 are complete.

- Repo scaffolded; CMake build links `Qt6::Core` + `Qt6::Qml` + `Qt6::Network`
  + `Qt6::DBus` + `libgpiod`/`libgpiodcxx`. `ldd` shows those libs plus
  `libdbus-1`. No `QtQuick`, no `QtGui`.
- `main.cpp` dispatches `--help`, `--version`, `-e`, `.js`, `.qml`.
- JS mode (`runner.cpp`) and QML mode (`qml_runner.cpp`) — both strip
  shebang while preserving line numbers (`#!...` → `//...`).
- Runtime globals: `argv`, `__filename`, `__dirname`, `exit(code)`,
  `require()`, `setTimeout`/`setInterval`/`clearTimeout`/`clearInterval`,
  `signalToPromise(obj, signalName)`, `onSignal(sigName, callback)`.
- `EventTracker` auto-quit for JS mode (sync-only scripts exit cleanly
  without an explicit `exit()`). QML mode does NOT call
  `topLevelFinished()` — declarative async (Timer, bindings) is invisible
  to the tracker, so QML scripts exit on explicit `exit()` / `Qt.quit()`
  only.
- CommonJS `require()` — relative resolution, `DOSJS_PATH`,
  `/usr/lib/dosjs/js`; `.js` and `.json`; realpath cache; cycle-safe via
  tentative insert.
- Qt bindings registered as JS globals via `engine.newQMetaObject`:
  - `QIODevice` (`JsIoDevice`) — enum-only, not instantiable.
  - `QFile` (`JsFile`) — read/write/seek/exists/remove + flags.
  - `QProcess` (`JsProcess`) — start, signals, exitCode/exitStatus,
    state, stdout/stderr capture, stdin write, terminate/kill,
    setWorkingDirectory, setEnvironment (`{KEY:"val"}` map),
    setStandardInputFile/OutputFile/ErrorFile,
    setProcessChannelMode (MergedChannels/Forwarded*), `startDetached`
    (returns PID or -1), ProcessState/ExitStatus/ProcessError/
    ProcessChannelMode enums.
  - `QDir` (`JsDir`) — path queries, mkdir/mkpath/rmdir/rmpath,
    cd/cdUp, entryList (with name-filter overload), rename/remove,
    Filter/SortFlag enums.
  - `QFileInfo` (`JsFileInfo`) — path decomposition, type checks
    (isFile/isDir/isSymLink/isHidden/isReadable/isWritable/isExecutable),
    size, setFile, timestamps (lastModified/lastRead/birthTime as JS Date),
    symLinkTarget, owner/group/ownerId/groupId, permissions (QFlag int).
  - `QFileSystemWatcher` (`JsFileSystemWatcher`) — addPath/addPaths,
    removePath/removePaths, files/directories; inherits `fileChanged`
    and `directoryChanged` signals which work via `.connect()` and
    `signalToPromise`. Retains the EventTracker while at least one path
    is being watched so a watcher used with raw `.connect(fn)` (no
    promise) keeps the loop alive.
  - `QSysInfo` (`JsSysInfo`) — singleton via `engine.newQObject()`;
    machineHostName, kernelVersion, kernelType, productType,
    productVersion, prettyProductName, currentCpuArchitecture, buildAbi
    (all `QString`); machineUniqueId, bootUniqueId (`QByteArray` →
    `ArrayBuffer`; call `.toString()` for the text view). Callable as
    `QSysInfo.foo()` (no `new`).
  - `QTimer` (`JsTimer`) — start/stop, `interval` and `singleShot` as
    Q_PROPERTY (NOT methods — see V4 quirk #13), isActive, timerId,
    `timeout` signal. Retains the EventTracker while running so a bare
    `new QTimer(); t.timeout.connect(fn); t.start(N)` doesn't auto-quit
    before the callback fires.
  - `QUrl` (`JsUrl`) — parse/decompose/mutate URLs, isValid/isLocalFile,
    scheme/host/port/path/query/fragment/fileName, toLocalFile,
    ParsingMode/UrlFormattingOption enums.
  - `QDateTime` (`JsDateTime`) — ISO construction, `format(fmt)`,
    toString (ISO), epoch round-trip (toSecsSinceEpoch/setSecsSinceEpoch),
    date/time components (year/month/day/hour/minute/second),
    addDays/addMonths/addYears/addSecs/addMSecs (in-place mutation).
  - `QRegularExpression` (`JsRegularExpression`) — match, capture (returns
    QStringList of captured groups), allCaptures (global match), replace,
    split (Array.prototype.split semantics — emits empty leading/trailing
    segments, including `[""]` for an empty subject), isValid/errorString,
    PatternOption enums plus `(pattern, opts)` ctor and
    `setPatternOptions(opts)` / `patternOptions()`.
  - `QTcpSocket` (`JsTcpSocket`) — connectToHost/disconnectFromHost,
    waitForConnected/ReadyRead/Disconnected/BytesWritten, readAll/readLine/
    write/close (re-exposed QIODevice methods as Q_INVOKABLE), state/error/
    errorString, bytesAvailable/bytesToWrite, localAddress/port,
    peerAddress/peerName/peerPort, isValid/socketDescriptor,
    setSocketOption/socketOption, abort. Signals: connected, disconnected,
    readyRead, bytesWritten, stateChanged, errorOccurred. Retains the
    EventTracker while connected. SocketState/SocketError/
    NetworkLayerProtocol/BindMode enums mirrored from QAbstractSocket.
  - `QUdpSocket` (`JsUdpSocket`) — bind/bindAddress, writeDatagram,
    readDatagram (returns data only, no sender info), hasPendingDatagrams,
    pendingDatagramSize, state/error/errorString, localAddress/port,
    close/abort (both release the EventTracker retain). Retains the
    EventTracker while bound. Same enum mirror as QTcpSocket.
  - `QNetworkRequest` (`JsNetworkRequest`) — value-type wrapper
    (QObject-with-member, like JsUrl). setUrl/url, setHeader/header,
    setRawHeader/rawHeader/hasRawHeader. KnownHeaders enum.
  - `QNetworkReply` (`JsNetworkReply`) — enum-only wrapper (like JsIoDevice).
    NetworkError enum for error constants.
  - `JsNetworkReplyWrapper` — internal wrapper returned by QNAM methods.
    V4 only exposes slots and Q_PROPERTY on raw `QObject*` pointers from
    `Q_INVOKABLE` — regular public methods like `readAll()`, `error()`,
    `errorString()`, `attribute()` are invisible. `JsNetworkReplyWrapper`
    re-exposes them as Q_INVOKABLE and forwards signals with clean types.
    Exposes: readAll/read, error/errorString, attribute(int)/statusCode(),
    bytesAvailable, abort/close. Signals: finished, errorOccurred(int),
    readyRead, downloadProgress. Not registered as a JS global — only
    obtained as return value of QNAM methods.
  - `QNetworkAccessManager` (`JsNetworkAccessManager`) — get/post/put/
    deleteResource/head. Accepts JsNetworkRequest instances. Returns
    JsNetworkReplyWrapper* (not raw QNetworkReply*). Retains the
    EventTracker per pending reply. Throws TypeError for non-QNetworkRequest
    arguments and returns null. Operation enum.
  - `QDBusInterface` (`JsDBusInterface`) — **composition-based** (contains
    a `QDBusInterface*` rather than subclassing it — subclassing causes V4
    to route through QDBusInterface's dynamic D-Bus metaobject and crash;
    see V4 quirk #18). Constructor: `new QDBusInterface(service, path,
    interface, bus)` where bus is `"session"` (default) or `"system"`.
    `call(method, args)` — synchronous, returns JS array or undefined on
    error; `callAsync(method, args, callback)` — callback receives
    `(argsArray, errorString)`; `subscribe(signal, callback)` — D-Bus
    signal subscription via QDBusConnection::connect; `isValid()`,
    `lastError()`, `serviceName()`, `objectPath()`, `ifaceName()`.
    D-Bus return values converted: primitives → JS primitives, QDBusObjectPath/
    QDBusSignature → strings, QDBusVariant → unwrapped, QVariantList →
    JS arrays, QVariantMap → JS objects. `callAsync` retains EventTracker.
  - `GpioChip` (`JsGpioChip`) — libgpiod 2.x chip wrapper. Open by path
    (`new GpioChip("/dev/gpiochip0")`) or index (`new GpioChip(0)`).
    `isOpen()`, `name()`, `label()`, `numLines()`, `close()`.
    `requestInput(offset)` → JsGpioLine* with both-edge detection enabled,
    retains EventTracker while active. `requestOutput(offset, value)` →
    JsGpioLine* (output, does not retain — release explicitly).
  - `GpioLine` (`JsGpioLine`, not directly constructible) — active GPIO
    line request. `getValue()` (0/1), `setValue(value)` (output only),
    `offset()`, `isValid()`, `release()`. Signal: `edgeEvent(type, offset)`
    where type is `GpioLine.RisingEdge` (1) or `GpioLine.FallingEdge` (2).
    Uses QSocketNotifier on the libgpiod request fd for event-loop
    integration. Constructor: gpiod exceptions caught; isValid() returns
    false on failure.
- Test harness: `tests/run_tests.sh` picks up `test_*.{js,qml,sh}`,
  supports a `// args: ...` directive at the top of script tests. 34/34
  tests pass.
- Test framework: `lib/test.js` provides `ok`, `equal`, `notEqual`, `throws`,
  `match`, `run`, `summary` as a CommonJS module. Used by `test_qsysinfo.js`,
  `test_qurl.js`, and `test_examples.js`.
- Example coverage: `tests/test_examples.js` runs all 28 examples as
  subprocesses via QProcess + signalToPromise, verifying exit codes and
  stdout content.

## V4 quirks worth knowing before adding bindings

These cost real time to discover; reading them first saves a build cycle
per quirk.

1. **Inherited `Q_ENUM`s don't propagate through `newQMetaObject()`.**
   Only enums declared on the registered class's own metaobject surface
   to JS — superclass enums are invisible. For wrappers whose useful
   enums live on a Qt base class (`QIODevice::OpenModeFlag`,
   `QProcess::ProcessState`, etc.), MIRROR the enum on the wrapper with a
   fresh `Q_ENUM` and pass-through values. See `js_io_device.h` and
   `js_process.h` for the pattern.

2. **V4 in Qt 6.8 does NOT accept `async`/`await` syntax.** Parser treats
   `async` as a plain identifier and errors on the following `function`.
   This affects both `engine.evaluate()` AND `engine.importModule()`.
   Promise/`Promise.resolve()`/`Promise.then()` all work — write tests
   and examples with `.then()` chains rather than top-level `await`.
   Revisit when Qt's V4 catches up (some Qt 6.x releases enable it; this
   build's package — `qt6-declarative 6.8.2+dfsg-7` — does not).

3. **JS signal handlers receive only the FIRST argument** of a multi-arg
   Qt signal. `void QProcess::finished(int code, ExitStatus status)`
   delivers `[code]` to a JS handler — `status` is lost. Workaround:
   inside the handler, read getters from the QObject itself
   (`p.exitCode()`, `p.exitStatus()`). Don't rely on signal args for
   anything beyond `args[0]`.

4. **`signalToPromise` releases its tracker via `inner.then(release)`,
   not inside the signal handler.** V4 doesn't drain microtasks before
   processing the next Qt event — releasing inside the C++/JS-bridge
   handler dropped the count to 0, scheduled an auto-quit, and killed
   the loop before the next chained `signalToPromise` could retain. The
   `.then`-release pattern queues the release in the same microtask
   batch as user `.then` handlers. Don't undo this in `src/promise.cpp`.

5. **Auto-quit uses a 5 ms `QTimer::singleShot`, not 0 ms.** Same root
   cause as #4. A zero-shot quit fires between `.then` steps and kills
   promise adoption chains (when a handler returns another promise). We
   tried `Promise.resolve().then(checkQuit)` — still races for the same
   reason. 5 ms is generous for any settle-up that doesn't involve real
   I/O. See `src/event_tracker.cpp::maybeQuit`. Don't drop the delay.

6. **`exit()` is sticky.** First call wins. A second `exit(0)` from an
   unrelated async chain would otherwise queue after `exit(1)` and
   downgrade the exit code (Qt's `QCoreApplication::exit()` honors the
   most-recent call within an iteration). See `src/exit.cpp`.

7. **`QCoreApplication::exit()` is a no-op if the event loop isn't
   running yet.** `Component.onCompleted` runs during
   `component.create()`, before `app.exec()`. Our `exit()` defers via
   `QTimer::singleShot(0, qApp, ...)` so it fires once the loop is up.

8. **`console.log` goes to stderr by default in Qt.** We install a
   `qInstallMessageHandler` in `main.cpp` that routes
   `QtDebugMsg`/`QtInfoMsg` to stdout and warn/error to stderr — the
   conventional scripting interpreter contract. Don't remove without
   updating `test_cli.sh` which depends on it.

9. **`globalThis.X = ...` inside `engine.evaluate()` does NOT mutate the
   engine's global object in QQmlEngine.** Pattern that works: evaluate
   a factory function, call it to get JS functions/objects, then install
   via `engine.globalObject().setProperty(...)`. Every global we install
   (`exit`, timers, `signalToPromise`, `require`) follows this.

10. **`QStringList` returned from `Q_INVOKABLE` is NOT a standard JS Array.**
    V4 converts it to an internal array-like object: indexing and `.length`
    work, `constructor.name === "Array"` is true, but `Array.isArray()`
    returns `false`. Don't use `Array.isArray()` to validate `QStringList`
    results in tests or scripts — check `typeof x.length === "number"`
    instead. The same applies to any `Q_INVOKABLE` method returning
    `QStringList`.

11. **V4 can't resolve same-name overloads differing by parameter count.**
    `Q_INVOKABLE void start(int msec)` and `Q_INVOKABLE void start()` both
    work as separate declarations (V4 picks the right one by arity). But
    `Q_INVOKABLE QString toString()` and `Q_INVOKABLE QString toString(const QString& fmt)`
    — V4 always calls the no-arg version and ignores the extra argument.
    Workaround: give them different names (e.g. `format(fmt)` instead of
    `toString(fmt)`). See `js_date_time.h` for the pattern.

12. **V4 can't pass wrapper objects as typed C++ reference parameters.**
    `Q_INVOKABLE qint64 daysTo(const JsDateTime& other)` — V4 can't convert
    a JS-side JsDateTime object to `const JsDateTime&`. It CAN pass to
    `QObject*`, `QString`, or primitive types. For cross-wrapper methods,
    either pass a primitive (e.g. an epoch int) or drop the method. Don't
    design APIs that take wrapper-typed parameters.

13. **Q_PROPERTY shadows same-name Q_INVOKABLE methods.** If a class has
    `Q_PROPERTY(int interval READ interval ...)` and
    `Q_INVOKABLE int interval()`, JS sees `t.interval` as a number (the
    property), not a function. `t.interval()` throws "not a function".
    Either use Q_PROPERTY only (property access `t.interval` / `t.interval = 5`)
    or Q_INVOKABLE only (method call `t.interval()`), never both for the
    same name. See `js_timer.h` — `interval` is a Q_PROPERTY, so use
    `t.interval` not `t.interval()`.

14. **`QFile::atEnd()` returns `true` immediately on `/proc` files.**
    `/proc` files report size 0 via `QIODevice::size()`, so `atEnd()` is
    true before any read. But `readLine()` still works — the data arrives
    on first access. For line-by-line reading of `/proc` files, use
    `while (true) { var line = f.readLine().toString(); if (!line.length) break; ... }`
    instead of `while (!f.atEnd())`. Normal files are unaffected.

15. **`QTimer::start()` with no arguments is a separate overload.** V4
    requires both `Q_INVOKABLE void start(int msec)` and
    `Q_INVOKABLE void start()` — omitting the no-arg overload causes
    "Insufficient arguments" when JS calls `t.start()` without a value.

16. **V4 only exposes slots and Q_PROPERTY on raw `QObject*` returned from
    `Q_INVOKABLE` — regular public methods are invisible.** If a
    `Q_INVOKABLE` returns a `QNetworkReply*`, `QFile*`, or any raw
    `QObject*`, JS can call its slots (e.g. `abort()`, `close()`) and
    read its Q_PROPERTYs, but `readAll()`, `error()`, `errorString()`,
    `bytesAvailable()` — which are plain public methods on `QIODevice`/
    `QNetworkReply` — will be `undefined`. This is NOT what the Qt docs
    suggest ("all public methods are accessible"). In practice only
    `Q_INVOKABLE`, slots, and Q_PROPERTYs on the exact dynamic type are
    reachable. Workaround: create a thin QObject wrapper (e.g.
    `JsNetworkReplyWrapper`) that re-exposes the needed methods as
    `Q_INVOKABLE`. This also applies to uncaught TypeErrors inside `.then()`
    callbacks — they silently reject the promise (see quirk #17).

17. **Uncaught exceptions inside `.then()` callbacks are silently
    swallowed by V4.** An exception thrown inside a `.then()` handler
    rejects the returned promise, but if that rejection is unhandled,
    V4 does not report it and execution continues. The practical risk:
    if a body-reading call fails with TypeError inside a `signalToPromise`
    `.then()`, the `assert` and `exit()` after it never run, but if the
    EventTracker has no other retains the process auto-quits with exit 0
    — silently passing a test that never actually ran. Always verify
    that `.then()` callbacks complete via an explicit `exit(0)` that
    you can confirm fires.

18. **`QDBusArgument::operator>>(QVariant&)` only works for the D-Bus variant
    type ('v') — calling it on plain elements (e.g. int32 inside 'ai') aborts.**
    When extracting elements from a D-Bus array, dict, or struct, you must use
    the typed operator>> matching the element's D-Bus signature: `int v; arg >> v`
    for 'i', `QString v; arg >> v` for 's', etc. Use `currentSignature()` to
    dispatch to the right overload at runtime. See `convertDbusArgument()` /
    `readElement()` in `js_dbus_interface.cpp` for the full dispatch table
    covering all basic D-Bus types plus nested complex types.

19. **Don't subclass `QDBusInterface` — its dynamic meta-object crashes V4.**
    `QDBusInterface` populates a *dynamic* meta-object at runtime from D-Bus
    introspection data. When V4 tries to dispatch a call through the combined
    static+dynamic meta-object (e.g. `iface.isValid()`), it hits a slot
    from the dynamic table, tries to copy a null `QVariant` return
    value, and segfaults. Workaround: use **composition** — keep a private
    `QDBusInterface* m_iface` and re-expose the needed operations as
    `Q_INVOKABLE` on the outer `JsDBusInterface` class. This gives V4 a
    static-only meta-object to dispatch through. See `js_dbus_interface.h`.
    Also: `QDBusInterface::isValid()` requires a successful introspection
    round-trip, which may not have completed before the event loop starts;
    checking `connection().isConnected() && !service().isEmpty()` is more
    reliable for scripts.

20. **Inherited slots from QObject base classes are not always surfaced through
    `newQMetaObject()`.** `QSettings::setValue`, `remove`, `clear`, `sync` are
    `public slots` in `QSettings` itself, but when `JsSettings` subclasses it
    with `Q_OBJECT`, V4 only dispatches slots/Q_INVOKABLEs declared on the
    registered class's own metaobject — not on superclass metaobjects even
    though Qt's `QMetaObject::superClass()` chains back. Workaround: re-expose
    the desired inherited slots as `Q_INVOKABLE` forwarders in the wrapper
    class, exactly like plain public methods (V4 quirk #16). This applies to
    any class that usefully inherits `public slots` from a parent — check
    before assuming inherited slots are reachable.

21. **`Q_ENUM`s declared on a singleton registered via `newQObject()` are not
    automatically surfaced as JS properties.** Unlike `newQMetaObject()` (which
    exposes enums on the constructor object), `newQObject()` wraps an instance
    and only surfaces slots/Q_INVOKABLEs/Q_PROPERTYs. Enum constants must be
    copied explicitly. The helper `copyEnumsToJsValue(spVal, &Foo::staticMetaObject)`
    in `register_all.cpp` iterates the metaobject's enumerators and calls
    `setProperty(key, value)` for each. Use it whenever a singleton (registered
    via `newQObject()`) needs enum access alongside method calls.

22. **Bindings that retain `EventTracker` must store the pointer as
    `thread_local`** once `Worker` is in play. Each worker thread runs its
    own `QQmlEngine` + `EventTracker`, and bindings created inside the
    worker need to retain *their* tracker, not the main thread's. A plain
    `static EventTracker* s_tracker` is shared across threads and would
    cause the main loop to be retained by worker objects. Pattern:
    declare `static thread_local EventTracker* s_tracker` in the wrapper
    header. Applies to `JsTimer`, `JsTcpSocket`, `JsUdpSocket`,
    `JsNetworkAccessManager`, `JsFileSystemWatcher`, `JsDBusInterface`,
    `JsGpioChip`, `JsWorker` — anything with a
    `retainTracker()/releaseTracker()` pair (or, for `JsWorker`, the
    equivalent `m_retainedTracker` flag).

23. **`QJSEngine::importModule()` is the only way to run ES module code in
    V4.** `engine.evaluate(src)` parses `import`/`export` as syntax errors.
    The module must live in a file — there is no `evaluateModule(src)`
    overload. Relative imports inside `.mjs` are resolved by V4 itself
    against the importing file; the dosjs `importModule(path)` global
    resolves the entry path against the caller's `__dirname` before
    handing the absolute path to V4. Errors come back as a value
    (`ns.isError()`), not thrown — check explicitly. `async`/`await`
    inside `.mjs` is still rejected by V4 (quirk #2).

24. **A worker thread's `QQmlEngine` must be constructed inside the
    thread's started-lambda, not moved in via `moveToThread()`.** V4 ties
    handles to the constructing thread; moving the engine later crashes
    on the first `evaluate()`. The `Worker` pattern (`src/worker.cpp`)
    declares `QQmlEngine engine;` and a local `QEventLoop loop;` on the
    worker stack inside
    `connect(thread, &QThread::started, ..., [self, scriptPath](){ ... })`,
    installs globals + bindings there, runs the script, then calls
    `loop.exec()` to wait for messages. `EventTracker::setQuitFn` is
    pointed at `loop.quit()` so the worker's own auto-quit cleanly exits
    the local loop instead of trying (vainly) to quit the main
    `QCoreApplication`. Main→worker messages go via a `WorkerInbox`
    `QObject` living on the worker thread: `QMetaObject::invokeMethod(inbox,
    "deliver", Qt::QueuedConnection, ...)` wakes the worker's event
    dispatcher automatically — no polling.

25. **`Worker::terminate()` must NOT chain `finished → deleteLater` on the
    thread.** When terminate is called from inside a JS message callback,
    the destruction races with the dispatch path and segfaults. Pattern:
    `terminate()` only requests interruption + `quit()`s the loop;
    ownership stays with `JsWorker`, and the destructor does a bounded
    `wait()` (then hard `terminate()` if still running) before
    `delete m_thread`. See `JsWorker::terminate()` / `~JsWorker()`.

26. **Cross-thread `Worker` messages are JSON-serialized via the engine's
    own `JSON.stringify` / `JSON.parse`.** Both sides ship a `QString`
    across the thread boundary via
    `QMetaObject::invokeMethod(Qt::QueuedConnection)`. Using the engine's
    JSON globals (instead of `QJsonDocument::fromVariant` or
    `engine.evaluate("(" + json + ")")`) gives standard JSON semantics
    for free and is faster than re-parsing as JS. Anything not
    representable as JSON (functions, `QObject*` wrappers, `ArrayBuffer`s,
    cyclic graphs) won't survive the trip; the main side raises a
    `TypeError` from `postMessage` when stringify yields `undefined`.
    Pre-serialize binary payloads (e.g. base64) if needed.

## QByteArray ↔ JS interop (relevant for future bindings)

- `QFile::readAll()` and `QProcess::readAllStandardOutput()` return
  `QByteArray`, which Qt auto-converts to a JS `ArrayBuffer`.
- `ArrayBuffer.prototype.toString()` is overridden by Qt's V4 to return
  the bytes as a (UTF-8) string — convenient for text scripting. Not
  standard JS but matches CLAUDE.md's "Provide `.toString()`" line.
- Writing accepts an `ArrayBuffer` (auto-converts back to `QByteArray`):
  `f.write(new Uint8Array([...]).buffer)`.
- For binary work, wrap in `new Uint8Array(buf)` for index/length access.

## Next steps

- **v0.2 is complete**: QtNetwork bindings (QTcpSocket, QUdpSocket,
  QNetworkAccessManager, QNetworkRequest, QNetworkReply,
  JsNetworkReplyWrapper) and POSIX signal handling (`onSignal()`). 31/31
  tests pass.
- **v0.3 is complete**: `QDBusInterface` (composition-based, see V4 quirk
  #18); `GpioChip` + `GpioLine` libgpiod 2.x wrappers with QSocketNotifier
  edge-event integration. 34/34 tests pass (includes roundtrip test with
  Python D-Bus server; GPIO chip tests skipped on machines without
  `/dev/gpiochip0`).
- **v0.4 is complete**: `QSettings`, `QStandardPaths`, `QTextStream`,
  `QCryptographicHash`, `QTemporaryFile`, `QTemporaryDir`, `QStorageInfo`,
  `QSaveFile`. 42/42 tests pass. Also added `QDir::removeRecursively()`.
  New pattern: `copyEnumsToJsValue()` helper in `register_all.cpp` for
  singletons registered via `newQObject()` that need enum constants.
- **v0.5 is complete**: ESM main scripts (`.mjs` via
  `QJSEngine::importModule`); `importModule(path)` dynamic-load global
  usable from any script mode (JS, QML, .mjs); `Worker` class wrapping a
  `QThread` with its own `QQmlEngine` and full binding surface, message
  passing via JSON. Per-thread `EventTracker` retention required making
  `s_tracker` `thread_local` in every binding that retains the loop
  (`JsTimer`, `JsTcpSocket`, `JsUdpSocket`, `JsNetworkAccessManager`,
  `JsDBusInterface`, `JsFileSystemWatcher`, `JsGpioChip`). 47/47 tests
  pass.
- **v0.6 pre-work**: ArrayBuffer ↔ QVariant round-trip confirmed via spike
  (`tests/test_arraybuffer_variant.js`). V4 auto-converts ArrayBuffer →
  `QVariant(QByteArray)` on input and `QVariant(QByteArray)` → ArrayBuffer
  on output — no custom conversion needed in the SQL wrapper.
- **v0.6 is complete**: `QtSql` integration via `QSqlDatabase` and
  `QSqlQuery` wrappers (`js_sql_database.{cpp,h}`, `js_sql_query.{cpp,h}`).
  SQLite primary target; whatever drivers the host Qt build ships are
  available via `QSqlDatabase.drivers()`. `QSqlError` / `QSqlRecord`
  exposed as plain JS objects (no wrapper class). BLOB columns round-trip
  through `ArrayBuffer ↔ QByteArray` via V4's built-in marshalling.
  `close()` is more aggressive than Qt's: calls `removeDatabase()` to
  free the registry slot. `QSqlDatabase.addDatabase` / `.drivers` /
  `.isDriverAvailable` installed as JS shims on the constructor object
  (same pattern as `QCryptographicHash.hash`). Buildroot config selects
  `BR2_PACKAGE_QT6BASE_SQLITE`. Version bumped to 0.6.0. All tests pass
  (test_qsqldatabase, test_qsqlquery, test_qsqlquery_extra,
  test_sql_roundtrip, test_sql_worker).
- **v0.7 (in progress)**: TUI module — see `plans/tui.md`. **Milestones 1–3
  complete**.

  Milestone 1: `Tui.Screen` registered via
  `qmlRegisterType<TuiScreen>("Tui", 1, 0, "Screen")`. On
  `componentComplete()` it acquires raw mode + alt screen + cursor hide
  (`src/tui/terminal/raw_mode.{cpp,h}`), with crash-safe restore via
  destructor, `std::atexit`, and async-signal-safe handlers for
  `SIGSEGV`/`SIGABRT`/`SIGBUS`/`SIGFPE`/`SIGILL` (re-raise with default
  handler after `tcsetattr` + `::write` of the precomputed restore byte
  sequence). Construction is single-instance per process (§7.13),
  main-thread only (§7.14), and requires `isatty(STDOUT_FILENO)`; failed
  checks raise via `qmlEngine(this)->throwError`. No rendering, items,
  layout, or input parsing yet — those land in milestones 2+. While a
  `Screen` is active, `console.log` still goes straight to the alt
  screen (frame-tearing documented; the message-handler redirect from
  §7.6 lands with rendering). Tests live under `tests/test_tui_*.sh`
  with QML fixtures under `tests/fixtures/tui_*.qml`; they use
  `script(1)` to attach a PTY so the harness doesn't need a controlling
  terminal.

  Milestone 2: cell buffer + ANSI emitter (`src/tui/render/`). `Cell`
  packs `{ uint32_t ch, fg, bg; uint8_t attrs }` (UCS-4 codepoints per
  decision §7a; emoji / non-BMP safe). `tui::CellBuffer` is a flat
  `QVector<Cell>` grid with `putString()` that honors wide chars
  (`wcwidth(3)`) — the right half of a 2-wide char is stored as
  `ch == 0` (`kWideContinuation`) and skipped by the emitter.
  `tui::emitFull(buf, tier, out)` does a full-screen redraw: cursor
  home per row, coalesces same-style runs into a single SGR, emits a
  trailing `ESC[0m`. Style coalescing normalizes fg/bg to "default" at
  Mono tier so coalescing isn't tripped by colors-no-one-will-see.
  No diffing yet — that's milestone 7. Color tier
  (`tui::ColorTier::Mono/Ansi16/Ansi256/Truecolor`) is detected from
  `$NO_COLOR` (forces Mono) / `$COLORTERM` (`truecolor`/`24bit`
  case-insensitive → Truecolor) / `$TERM` (`*-256color` → 256, else 16).
  Truecolor inputs quantize down on 256/16 via xterm's standard
  6×6×6 + grayscale palette. Exposed to scripts as a QML singleton
  `Render` (use `import Tui 1.0 as Tui` → `Tui.Render.render({cols,
  rows, tier?, puts:[{col,row,text,fg?,bg?,attrs?},...]})` returns the
  ANSI bytes as a string; `Tui.Render.detectPalette()` returns the
  detected tier name). Tests: `tests/test_tui_render.qml` (no PTY
  needed) + `tests/test_tui_palette.sh` (env-var matrix).

  Milestone 3: `Tui.Item` base + `Tui.Label` widget. `TuiItem`
  (`src/tui/tui_item.{cpp,h}`) provides `x`, `y`, `width`, `height`,
  `visible` Q_PROPERTYs, a `children` default property (QQmlListProperty),
  and a virtual `paint(CellBuffer&, ColorTier)` method. Geometry changes
  call `scheduleRender()` which walks the parent chain to find the
  `TuiScreen` and arms a coalescing 0-ms `QTimer::singleShot`. `TuiLabel`
  (`src/tui/widgets/label.{cpp,h}`) adds `text`, `fg` (0xRRGGBB or -1 for
  default), `bg` properties; `paint()` calls `putString()` into the cell
  buffer clipped to the label's allocated width so overflow cannot
  corrupt adjacent siblings. `TuiLabel` has a Yoga measure function that
  reports the natural text width (cell-accurate for wide chars). `TuiScreen`
  now inherits `TuiItem` and drives the render pipeline:
  `componentComplete()` acquires `RawMode`, detects color tier, gets
  terminal size (falls back to 80×24 if `TIOCGWINSZ` returns 0), and
  performs the initial render. `doRender()` clears the cell buffer,
  iterates children calling `paint()`, and emits the full-screen ANSI via
  `emitFull()`. `scheduleRender()` coalesces multiple property changes
  within one event-loop tick into a single re-render. Property bindings
  work end-to-end: `Label { text: root.greeting }` re-renders when
  `greeting` changes. No layout engine yet — widgets render at explicit
  `x`/`y`/`width`/`height`. Tests: `tests/test_tui_label.sh` +
  `tests/fixtures/tui_label.qml` (static + property-binding re-render),
  `tests/test_tui_inspect.sh` + `tests/fixtures/tui_inspect.qml`
  (multi-label inspect), `tests/test_tui_label_edge.sh` +
  `tests/fixtures/tui_label_edge.qml` (visibility, overlap, OOB, unicode,
  nesting). `tests/test_tui_label_clip.sh` + `tests/fixtures/tui_label_clip.qml`
  (text overflow clipped to label width).

  Milestone 4: Yoga flexbox layout engine (`src/tui/tui_layout.{cpp,h}`).
  `TuiItem` now owns a `YGNodeRef` Yoga node; `TuiScreen` is the Yoga root.
  Every `doRender()` runs a full Yoga layout pass before painting:
  `YGNodeCalculateLayout(root, cols, rows, LTR)` → `applyLayoutResults()`
  converts Yoga's parent-relative positions to absolute screen coordinates.
  Layout types registered in `Tui 1.0`: `Hbox` (row flex) and `Vbox`
  (column flex), each with `spacing`, `justifyContent`, `alignItems`,
  `padding` properties. Attached property type `Tui` (registered as
  `qmlRegisterUncreatableType`) provides `fillWidth`, `fillHeight`,
  `preferredWidth/Height`, `minimumWidth/Height`, `maximumWidth/Height`,
  `alignment`, `margins`, `leftMargin/topMargin/rightMargin/bottomMargin`
  per-item constraints (`src/tui/tui_attached.{cpp,h}`). Attached-prop
  changes call `scheduleLayout()` → `scheduleRender()`. `TuiItem::~TuiItem`
  removes the item from both the Yoga tree and the parent's `m_children`
  vector so dynamic deletion doesn't leave dangling pointers. The `margins`
  shorthand is applied unconditionally so a binding that resets it to 0
  clears the Yoga margin; per-edge margins keep a `> 0` guard to avoid
  inadvertently zeroing edges that should inherit from the shorthand.
  `maximumWidth/Height` zero maps to `YGUndefined` (unconstrained) rather
  than a literal zero-width cap. `quantize256` grayscale boundary fixed:
  threshold is `r > 247` (not `> 248`; r=248 previously computed index 256,
  which is out-of-range for the 256-color palette). `putString()` now takes
  an optional `maxCol` parameter; a wide char that would straddle the clip
  boundary is skipped entirely rather than writing an orphaned leader cell.
  Tests: `tests/test_tui_layout.sh` (Hbox, Vbox, fillWidth, nested layout),
  `tests/test_tui_margin_zero.sh` + `tests/fixtures/tui_margin_zero.qml`
  (margin cleared to 0 via binding). `test_tui_render.qml` extended with
  quantize256 boundary and wide-char-at-last-column regression cases.
  Examples: `examples/tui-center.qml`, `examples/tui-columns.qml`,
  `examples/tui-dashboard.qml`, `examples/tui-clock.qml` (live clock via
  QTimer), `examples/tui-progress.qml` (animated progress bar).

## Files added beyond the original layout

- `tests/test_cli.sh` — shell-driven tests for CLI surface (exit codes,
  `-e`, `--version`, uncaught errors, shebang, `exit()` sticky,
  `Qt.formatDateTime`). `run_tests.sh` picks up `test_*.sh` alongside
  `.js`/`.qml`.
- `tests/test_require_path.sh` — tests `DOSJS_PATH` env-var resolution
  (single dir and colon-separated multi-dir).
- `tests/fixtures/` — fixture modules for `test_require.js`
  (`greet.js`, `data.json`, `cycle-a.js`, `cycle-b.js`).
- `tests/test_argv.js`, `tests/test_autoquit.js`, `tests/test_require.js`,
  `tests/test_qfile.js`, `tests/test_qfile.qml`, `tests/test_qprocess.js`,
  `tests/test_timers.js`, `tests/test_qml_no_autoquit.qml`,
  `tests/test_qml_sync_exit.qml`, `tests/test_qdir.js`,
  `tests/test_qfileinfo.js`, `tests/test_qfilesystemwatcher.js`,
  `tests/test_qsysinfo.js`, `tests/test_qtimer.js`, `tests/test_qurl.js`,
  `tests/test_qdatetime.js`, `tests/test_qregularexpression.js`,
  `tests/test_examples.js`.
- `lib/test.js` — CommonJS test framework
  (ok/equal/notEqual/deepEqual/throws/match/run/summary).
- `tests/test_qtimer_autoquit.js` — regression for bare `new QTimer()`
  staying alive without a setTimeout safety (verifies `JsTimer` retains
  the EventTracker).
- `examples/argv.js`, `examples/countdown.js`,
  `examples/qt-helpers.js`, `examples/require-demo.js` (+ `lib/`),
  `examples/clock.qml`, `examples/cpuinfo.js`, `examples/run.js`,
  `examples/pipe.js`, `examples/ls.js`, `examples/du.js`,
  `examples/watch-dir.js`, `examples/sysinfo.js`, `examples/find.js`,
  `examples/tee.js`, `examples/mkdir.js`, `examples/sysinfo.qml`,
  `examples/timer-objects.js`, `examples/url-parse.js`,
  `examples/timestamp.js`, `examples/grep.js`,
  `examples/stat.js` (mini `stat` — exercises QFileInfo timestamps,
  owner/group, permissions, symLinkTarget),
  `examples/logrun.js` (redirect a child's streams to log files via
  QProcess.setStandardOutputFile/ErrorFile + MergedChannels).
- `src/qt_bindings/js_tcp_socket.{h,cpp}` — QTcpSocket wrapper.
- `src/qt_bindings/js_udp_socket.{h,cpp}` — QUdpSocket wrapper.
- `src/qt_bindings/js_network_request.{h,cpp}` — QNetworkRequest value-type wrapper.
- `src/qt_bindings/js_network_reply.{h,cpp}` — QNetworkReply enum-only wrapper.
- `src/qt_bindings/js_network_reply_wrapper.{h,cpp}` — reply wrapper returned
  by QNAM methods; re-exposes readAll/error/errorString/statusCode/attribute
  as Q_INVOKABLE and forwards signals (see V4 quirk #16).
- `src/qt_bindings/js_network_access_manager.{h,cpp}` — QNetworkAccessManager wrapper.
- `src/signal_handler.{h,cpp}` — self-pipe + QSocketNotifier POSIX signal handler.
  Each OS signal handler is installed only when a callback is registered for
  that specific signal; unregistered signals retain their default action.
  Destructor restores only intercepted signals, not all five.
- `tests/test_tcp_socket.js` — TCP echo client test (socat echo server).
- `tests/test_tcp_error.js` — TCP connection-refused error path.
- `tests/test_udp_socket.js` — UDP sendto/recvfrom test.
- `tests/test_udp_close.js` — UDP close() releases EventTracker; auto-quit fires.
- `tests/test_http.js` — HTTP GET test (socat raw server).
- `tests/test_nam_post.js` — HTTP POST, connection-refused error, bad-arg TypeError.
- `tests/test_signal_handler.js` — SIGUSR1 self-signal test.
- `tests/test_signal_regression.sh` — regression: onSignal("SIGUSR1") must not
  intercept SIGUSR2 (verifies per-signal OS handler installation).
- `examples/tcp-echo-client.js` — connect to TCP echo server.
- `examples/http-get.js` — fetch URL, print status and body.
- `examples/http-post.js` — POST JSON body, print status and response.
- `examples/signal-handler.js` — daemon-style graceful shutdown on SIGTERM/SIGINT.
- `examples/udp-logger.js` — bind UDP port, print timestamped datagrams in loop.
- `examples/reload-on-sighup.js` — SIGHUP reload + SIGTERM/SIGINT shutdown.
- `src/qt_bindings/js_dbus_interface.{h,cpp}` — QDBusInterface composition
  wrapper (V4 quirk #18); call/callAsync/subscribe; D-Bus type conversion.
- `src/qt_bindings/js_gpio_chip.{h,cpp}` — libgpiod 2.x GpioChip wrapper.
- `src/qt_bindings/js_gpio_line.{h,cpp}` — GpioLine wrapper with
  QSocketNotifier edge-event integration.
- `tests/test_dbus.js` — D-Bus test against `org.freedesktop.DBus`
  (isValid, sync call, async call, error path).
- `tests/test_dbus_roundtrip.js` — full roundtrip via Python server:
  all `QDBusInterface` methods (call/callAsync/subscribe), all basic
  D-Bus types (string/int/bool/array/dict/variant), error path.
- `tests/helpers/dbus_server.py` — Python `dbus-python` server used by
  `test_dbus_roundtrip.js`; exports `Hello`, `Add`, `Echo`, `Negate`,
  `Range`, `Info`, `EmitGreeting` + `Greeting` signal, `RaiseFault`.
- `tests/test_gpio.js` — GPIO test; skips gracefully without hardware.
- `examples/dbus-query.js` — list session bus names via `QDBusInterface`.
- `examples/gpio-blink.js` — blink LED on GPIO output line (skips without hardware).
- `examples/gpio-watch.js` — watch GPIO input line for edge events (skips without hardware).
- `src/qt_bindings/js_settings.{h,cpp}` — QSettings wrapper; 0-arg and (path, format) ctors; setValue/value/contains/remove/clear/sync/groups/arrays; Format/Scope/Status enums.
- `src/qt_bindings/js_standard_paths.{h,cpp}` — QStandardPaths singleton; enums copied onto the JS object via `copyEnumsToJsValue()` in `register_all.cpp`.
- `src/qt_bindings/js_text_stream.{h,cpp}` — QTextStream wrapper; takes `QObject*` in ctor (V4 quirk #12); Status/Encoding enums.
- `src/qt_bindings/js_cryptographic_hash.{h,cpp}` — QCryptographicHash wrapper; incremental `addData`/`result`/`resultHex`/`reset`; `hash`/`hashHex` JS shims installed by `register_all.cpp`.
- `src/qt_bindings/js_temporary_file.{h,cpp}` — QTemporaryFile subclass; re-exposes QFile methods.
- `src/qt_bindings/js_temporary_dir.{h,cpp}` — QTemporaryDir value-type wrapper.
- `src/qt_bindings/js_storage_info.{h,cpp}` — QStorageInfo value-type wrapper; index API (`mountedVolumesCount` + `mountedVolume(i)` + `root()`).
- `src/qt_bindings/js_save_file.{h,cpp}` — QSaveFile subclass; `commit()`/`cancelWriting()`.
- `tests/test_qsettings.js`, `tests/test_qstandardpaths.js`, `tests/test_qtextstream.js`, `tests/test_qcryptographichash.js`, `tests/test_qtemporaryfile.js`, `tests/test_qtemporarydir.js`, `tests/test_qstorageinfo.js`, `tests/test_qsavefile.js` — v0.4 test suite (42 total).
- `examples/settings.js` — read/write INI config via QSettings.
- `examples/hash-file.js` — stream a file through QCryptographicHash, print hex digest.
- `examples/with-tempdir.js` — create temp dir, populate, list, auto-clean.
- `examples/atomic-write.js` — QSaveFile commit vs. cancelWriting demo.

### v0.5 (ES modules + Worker)
- `src/esm_loader.{h,cpp}` — `ModuleLoader` (exposed as `importModule()`
  JS global) + `runEsmFile()` for `.mjs` main scripts. Resolution mirrors
  `require()`; tries `.mjs` then `.js`; canonical-path cache.
- `src/worker.{h,cpp}` — `JsWorker` + private `WorkerThread` + `WorkerBridge`.
  Each worker spins up its own `QQmlEngine` + `EventTracker` on the
  worker thread, installs the full binding surface, supports both `.js`
  and `.mjs` worker scripts. Messages are JSON across the thread
  boundary; main↔worker dispatch via `QMetaObject::invokeMethod`
  (queued) and a mutex-guarded inbox respectively.
- Thread-affinity fix: `s_tracker` made `thread_local` in
  `js_timer.{h,cpp}`, `js_tcp_socket.{h,cpp}`, `js_udp_socket.{h,cpp}`,
  `js_network_access_manager.{h,cpp}`, `js_file_system_watcher.{h,cpp}`,
  `js_dbus_interface.{h,cpp}`, `js_gpio_chip.{h,cpp}` (see V4 quirk #22).
- `tests/test_esm.mjs`, `tests/test_esm_chain.mjs`,
  `tests/test_esm_from_js.js`, `tests/test_esm_globals.mjs` — ESM tests.
- `tests/fixtures/esm_mod.mjs`, `esm_mod_b.mjs`, `esm_mod_chain.mjs` —
  ESM fixtures.
- `tests/test_worker.js`, `tests/test_worker_terminate.js` — Worker
  tests.
- `tests/fixtures/worker_echo.js`, `worker_counter.js` — Worker fixtures.
- `examples/esm-demo.mjs` — `.mjs` main script using `import`.
- `examples/worker-demo.js`, `examples/worker_task.js` — Worker
  request/response demo.
- `main.cpp` / `engine_setup.{h,cpp}` updated to dispatch `.mjs` files
  and install `importModule()` on every engine (main + workers).
- `register_all.cpp` exposes `Worker` global; CMake adds the two new
  TUs; version bumped to `0.5.0` in `CMakeLists.txt`, `main.cpp`, and
  `tests/test_cli.sh`.

### v0.6 pre-work (ArrayBuffer ↔ QVariant spike)
- `tests/test_arraybuffer_variant.js` — confirms that V4 auto-converts
  `ArrayBuffer → QVariant(QByteArray)` on input and `QVariant(QByteArray) →
  ArrayBuffer` on output through `const QVariant&` parameters and `QVariant`
  return values. Also verifies `Uint8Array.buffer` binary round-trip (including
  `0x00`/`0xFF` bytes) and null/scalar handling. This means `JsSqlQuery`
  `bindValue`/`value()` need no custom conversion code for BLOB columns.
- `plans/database.md` — full design plan for the v0.6 QtSql module.

### v0.6 (QtSql / SQLite)
- `src/qt_bindings/js_sql_database.{h,cpp}` — `QSqlDatabase` wrapper.
  Auto-named connections (`dosjs_conn_N`), or explicit name via second
  ctor arg. `close()` calls both `QSqlDatabase::close()` AND
  `removeDatabase()` to free the registry slot (irreversible — construct
  a new `QSqlDatabase` to reopen). Destructor also removes as a backstop.
  `lastError()` returns a plain JS object
  `{ type, text, driverText, databaseText, nativeCode, isValid }`.
- `src/qt_bindings/js_sql_query.{h,cpp}` — `QSqlQuery` wrapper. Parented
  to its `JsSqlDatabase` (`setParent(db)`) so Qt destroys queries before
  the parent database. `bindValue(placeholderOrIndex, value)` handles
  both `:name` and `?` styles (numeric placeholder → positional).
  `addBindValue([...])` accepts an array for `execBatch()`. `value()`,
  `record()` use `variantToJs()` which special-cases `QDate`/`QTime`/
  `QDateTime` → JS `Date`. NULL ↔ `null`/`undefined`. BLOB ↔ ArrayBuffer
  works via V4's auto-conversion (no custom code).
- `register_all.cpp` — registers both wrappers; installs a private
  `SqlStaticHelper` QObject as `__dosjs_sql` and JS shims
  `QSqlDatabase.addDatabase` / `.drivers` / `.isDriverAvailable` on the
  constructor object. `drivers()` shim copies the `QStringList` into a
  real JS Array (sidestepping V4 quirk #10). `register_all.cpp` ends
  with `#include "register_all.moc"` because the helper is a Q_OBJECT
  defined in the .cpp file.
- `tests/test_qsqldatabase.js` (8 tests), `tests/test_qsqlquery.js`
  (12 tests, including BLOB round-trip with `0x00`/`0xFF` bytes), and
  `tests/test_sql_roundtrip.js` (end-to-end CREATE/INSERT/SELECT/
  rollback).
- `tests/test_qsqlquery_extra.js` (9 tests) — UNIQUE / NOT NULL
  constraint violations, two simultaneous file connections, `PRAGMA
  journal_mode = WAL` round-trip, `ALTER TABLE ADD COLUMN`,
  `executedQuery()`, `q.size() === -1` regression, positional
  `bindValue(int, val)`, post-`close()` graceful failure.
- `tests/test_sql_worker.js` + `tests/fixtures/sql_worker.js` — Worker
  thread owns its own `QSqlDatabase` connection (Qt requires per-thread
  connections); verifies SQL bindings don't grab the wrong thread's
  `EventTracker`.
- `examples/sqlite-demo.js` — in-memory CRUD demo.
- `examples/sqlite-persist.js` — persistent SQLite file demo (appends
  one row per invocation; rerun to see persistence).
- `examples/csv-to-sqlite.js` — stream a CSV into a SQLite table
  (`QFile` + `QTextStream` + transaction-wrapped prepared INSERT).
- `examples/http-cache.js` — SQLite-backed HTTP cache (QNAM GET +
  BLOB column); cached body served on 304.
- `examples/sqlite-worker.js` + `examples/sqlite-worker_task.js` —
  main thread enqueues work in SQLite; a `Worker` processes rows
  using its own connection.
- `examples/journal.js` — `add`/`list`/`since 1h`/`clear` journal;
  date arithmetic against ISO strings stored in TEXT column.
- `examples/proc-snapshot.js` — walk `/proc/*/status`, insert one row
  per PID, then query top-RSS and state counts.
- `examples/sqlite-repl.js` — minimal `sqlite3`-style REPL; reads SQL
  from stdin via `QFile("/dev/stdin")`, prints rows as TSV.
- `CMakeLists.txt` — adds `Qt6::Sql`; version bumped to `0.6.0`.
  `src/main.cpp`, `tests/test_cli.sh` updated to `0.6.0`.
- `buildroot/package/dosjs/Config.in` — selects
  `BR2_PACKAGE_QT6BASE_SQLITE` so the SQLite plugin builds on target.

### v0.7 TUI milestones (in progress)
- `src/tui/terminal/raw_mode.{cpp,h}` — POSIX raw-mode + alt-screen + cursor-hide;
  crash-safe restore via destructor, atexit, and fatal signal handlers.
- `src/tui/render/cell_buffer.{cpp,h}` — `tui::CellBuffer` (flat `QVector<Cell>`),
  `putString()` with wide-char (`wcwidth`) and optional `maxCol` clip, OOB guards.
  Wide chars that would straddle the clip boundary are skipped so no orphaned
  leader cell can be left without a continuation sentinel.
- `src/tui/render/ansi_emitter.{cpp,h}` — `emitFull()`, `detectColorTier()`,
  `quantize256/16`; `quantize256` grayscale threshold is `r > 247` (not `> 248`
  — the off-by-one produced index 256, an out-of-range value for the
  256-color palette).
- `src/tui/render/unicode_width.{cpp,h}` — `charWidth()` (wcwidth-backed),
  `ucs4FromQString()`, `appendUtf8()`.
- `src/tui/tui_item.{cpp,h}` — `TuiItem` base; Yoga node lifecycle; `children`
  default property; `scheduleRender()`/`scheduleLayout()`; `applyLayoutResults()`
  (converts Yoga parent-relative → absolute); `applyAttachedProps()` reads
  `TuiAttached` and pushes constraints to the Yoga node; destructor removes item
  from both the Yoga tree and the parent's `m_children` vector (dangling-pointer
  fix for dynamic deletion).
- `src/tui/tui_screen.{cpp,h}` — `TuiScreen` (inherits `TuiItem`); runs the
  Yoga layout pass in `doRender()`; `applyAttachedPropsTree()`; `inspect()`
  debug method; `scheduleRender()` with `m_renderPending` coalescing.
- `src/tui/tui_layout.{cpp,h}` — `TuiHbox` / `TuiVbox` (Yoga row/column flex);
  `spacing`, `justifyContent`, `alignItems`, `padding` properties.
- `src/tui/tui_attached.{cpp,h}` — `TuiAttached` attached-property provider
  (registered as `qmlRegisterUncreatableType<TuiAttached>("Tui",1,0,"Tui",...)`);
  `fillWidth/Height`, preferred/minimum/maximum width/height, alignment, margins.
  `margins` shorthand applied unconditionally (bindings can reset to 0);
  `maximumWidth/Height` 0 maps to `YGUndefined`; per-edge margins keep a
  `> 0` guard to avoid clobbering the shorthand.
- `src/tui/tui_render.{cpp,h}` — `TuiRender` QML singleton (`Tui.Render`);
  `render(spec)` builds a `CellBuffer` from a JS spec and returns ANSI bytes
  as a string; `detectPalette()` returns the color tier name.
- `src/tui/widgets/label.{cpp,h}` — `TuiLabel`; Yoga measure function for
  natural text width; `paint()` clips at `x() + width()` via `putString`
  `maxCol` to prevent overflow into adjacent siblings.
- `src/tui/register_tui.cpp` — registers `Item`, `Screen`, `Label`, `Hbox`,
  `Vbox`, `Render` (singleton), and `Tui` (attached provider).
- `tests/test_tui_screen.sh`, `tests/test_tui_render.qml`,
  `tests/test_tui_palette.sh`, `tests/test_tui_label.sh`,
  `tests/test_tui_label_edge.sh`, `tests/test_tui_inspect.sh`,
  `tests/test_tui_layout.sh`, `tests/test_tui_label_clip.sh`,
  `tests/test_tui_margin_zero.sh` — TUI test suite; most PTY-based tests
  use `script(1)` and verify via `Screen.inspect()`.
- `tests/fixtures/tui_smoke.qml`, `tui_label.qml`, `tui_label_edge.qml`,
  `tui_inspect.qml`, `tui_palette.qml`, `tui_double.qml`, `tui_layout.qml`,
  `tui_vbox_layout.qml`, `tui_fill_width.qml`, `tui_nested_layout.qml`,
  `tui_label_clip.qml`, `tui_margin_zero.qml` — QML test fixtures.
- `examples/tui-center.qml` — centered label (Vbox `justifyContent`/`alignItems`).
- `examples/tui-columns.qml` — column-aligned rows (Hbox + `preferredWidth`).
- `examples/tui-dashboard.qml` — system info dashboard (deep Hbox/Vbox nesting).
- `examples/tui-clock.qml` — live clock; QTimer updates two Label bindings
  every second (demonstrates QTimer + property bindings + Vbox centering).
- `examples/tui-progress.qml` — animated progress bar; QTimer drives a
  step counter; two Labels (filled / empty) update each tick
  (demonstrates colored backgrounds, Hbox + `preferredWidth`, timer teardown).

#### SQLite-specific behavior to remember
- SQLite stores DATETIME as TEXT with type affinity. The QSQLITE driver
  returns DATETIME columns **as strings**, not `QDateTime` — `variantToJs`
  only converts when the underlying driver returns a real `QDateTime`
  (e.g. PostgreSQL/MySQL drivers). Scripts using SQLite should call
  `new Date(str)` themselves, or store epoch ints. The `test_qsqlquery.js`
  "DATETIME column round-trip" case documents this.
- Duplicate column names in `q.record()` collapse to the last value (JS
  object keys can't repeat). Use `q.value(i)` by index for those queries
  or alias the columns.
- `q.size()` is `-1` for SQLite SELECTs (the driver can't report row
  counts before iteration); use `numRowsAffected()` for write statements.
- `lastInsertId()` returns a plain JS number (SQLite rowids are 64-bit
  but values above 2^53 truncate silently — accepted limitation).
