# Log library extraction — the Qt-only logging core as a reusable library

> **Status: DONE in-tree (2026-10-21), decisions taken (§8).** Steps 1–6 done (§9);
> separate repo (§7) deferred until a non-qorejs consumer exists. Builds on the finished
> `plans/done/010-qml-logging.md`; does not change logging behavior.

## 1. Goal

Make the non-TUI/WUI half of logging (`lib/log` + the `Qore.LogNet` sink)
consumable by any Qt 6 project, C++ or QML, without qorejs:

- a **C++ library** for Qt apps that never touch QML (`qCInfo` + backends);
- the existing **`Log` QML module** for any QML host;
- an optional **network sink** (Qt Network).

qorejs keeps working byte-identically: bare `Log` global, `import Log`,
`require('qore:lognet')`, `--serve` origin attribution, `LogView`.

Non-goals: a separate repo (§7, later and only on demand); new logging
features; moving `lib/log-view` (it is Tui-bound and stays in qorejs).

## 2. Current state (why this is cheap)

| Part | Links | qorejs coupling |
|---|---|---|
| `lib/log` → `log-module` (`import Log`) | Core + Qml | none in code — comments, plus the `# qorejs log opened` FileBackend header |
| `lib/qt-bindings/lognet` → `qore-lognet-module` | `log-module`, Core, Qml, Network | URI `Qore.LogNet`; `qorejs_register_module` entry for `require`; includes `lib/log` headers by source path |
| `lib/log-view` | Tui (pure QML) | stays |

Origin attribution is already link-free: hosts set dynamic properties
(`logOrigin` on a session `QQmlEngine`, `logOriginScope` on `qApp`) and
`LogCore` reads them. qorejs's `runtime-setup.cpp` reaches the singleton via a
throwaway `import Log` component — no symbol dependency either.

What blocks reuse today:

1. **No C++ API.** It is a QML plugin only; headers are not installed/exported,
   which is why lognet uses `target_include_directories(... lib/log)`.
2. **Qml/JS types inside the core.** `LogCore` includes `<QJSValue>`,
   `logger()` returns the `QJSValue`-based `Logger`, `callbackBackend()` takes a
   `QJSValue`, and origin tracking calls `qmlEngine(obj)`.
3. **No package/version** of its own; install layout is tied to the QML dir
   (lognet RPATH `$ORIGIN/../../Log`).
4. **Tests run only through qorejs** (`tests/test-log.sh`, `test-lognet*.js`).

## 3. Target layout

```
lib/log/                         self-contained CMake subproject, project(QoreLog VERSION x.y.z)
  CMakeLists.txt                 builds standalone OR via add_subdirectory
  core/                          libqorelog.so          Core only
    include/qorelog/log-core.h       LogCore, LogRecord, record<->map helpers
    include/qorelog/log-backend.h    LogBackend
    include/qorelog/log-filter.h     LogFilter
    include/qorelog/file-backend.h   FileBackend
  net/                           libqorelog-net.so      Core + Network
    include/qorelog/network-backend.h  NetworkBackend (plain C++)
  qml/                           Log QML module         Core + Qml, links core
    log-singleton, log-logger, log-callback-backend, origin resolver
  qml-net/                       Log.Net QML module     registers NetworkBackend
  tests/                         QtTest (C++) + qmltestrunner/qml (QML)
  cmake/QoreLogConfig.cmake.in
```

Names per §8.

### 3.1 The one hard rule: the core is SHARED

`LogCore` is process-global state (handler, ring, category registry, backend
list). If two `.so`s each statically embed it, a process gets two LogCores and
two chained handlers. So `libqorelog.so` is SHARED, and the QML plugin,
`libqorelog-net.so` and the app all link it. Exception: EMSCRIPTEN keeps
everything STATIC in the one qorejs executable (the existing
`QT_STATICPLUGIN` recipe) — one copy by construction there.

## 4. Code changes

### 4.1 Pull JS/QML out of `LogCore`

- **Logger cache.** `LogCore::logger(name)` today returns `Logger*`. Split:
  core gets `QLoggingCategory& category(const QString& name)` (owns the UTF-8 for
  process lifetime — quirk #36, `acquireCategory`); the `Logger` QObject cache
  moves to the QML layer, which wraps a core category.
- **`callbackBackend(QJSValue, QJSEngine*)`** moves to the QML layer (it only
  constructs `CallbackBackend` and hands it to `addBackend`).
- **Origin resolver.** Replace the hard `qmlEngine(obj)` call with a hook:

  ```cpp
  using LogOriginResolver = QString (*)(const QObject* receiver);
  static void LogCore::setOriginResolver(LogOriginResolver fn);
  ```

  Core keeps the qApp event filter and the `logOriginScope` qApp property
  (both Core-only). The QML module installs a resolver doing today's
  `qmlEngine(obj)->property("logOrigin")`. A Core-only app with no resolver
  gets scope-only attribution — strictly what it could have anyway.
- Drop `<QJSValue>` from `log-core.h`.

### 4.2 Network sink as plain C++

`NetworkBackend` keeps `QML_NAMED_ELEMENT` today. Move the class (no QML macros)
into `net/`; the `qml-net` module registers it (`QML_FOREIGN` or a thin
subclass). Header-path include of `lib/log` goes away — it links the exported
`QoreLog::Core` target.

### 4.3 Neutral strings

FileBackend header line → `# log opened` (check `tests/test-log.sh` for an
assertion on it first).

### 4.4 Public C++ API surface

Deliberately small; everything else stays private headers:

```cpp
#include <qorelog/log-core.h>
#include <qorelog/file-backend.h>

Q_LOGGING_CATEGORY(lcNet, "net")       // emission stays pure Qt

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QoreLog::LogCore::installOnce();
    auto* core = QoreLog::LogCore::instance();
    auto* fb = core->fileBackend("/var/log/app.log");
    fb->setFilter("net.*", QtWarningMsg);
    core->addBackend(fb);
    qCInfo(lcNet) << "link up";
    return app.exec();
}
```

Decided (§8): `namespace QoreLog`, plus C++-only `QtMsgType` overloads of
`setFilter` / `setDefaultLevel` beside the invokable string forms.
`LogCore::instance()` stays; no free functions.

## 5. Build & install

- `lib/log/CMakeLists.txt` works top-level (`project(QoreLog ...)`,
  `find_package(Qt6 6.5 COMPONENTS Core Qml Network)`) and as a subdirectory.
  Options: `QORELOG_BUILD_QML` (ON), `QORELOG_BUILD_NET` (ON),
  `QORELOG_BUILD_TESTS` (ON when top-level).
- Exported targets: `QoreLog::Core`, `QoreLog::Net`; QML modules install to
  `${QML_INSTALL_DIR}/Log` and `.../Log/Net`.
- `install(EXPORT ...)` + `QoreLogConfig.cmake` + `ConfigVersion` →
  `find_package(QoreLog)`.
- Libraries install to `${CMAKE_INSTALL_LIBDIR}`; QML plugins get an `$ORIGIN`
  RPATH to it (replaces lognet's `$ORIGIN/../../Log`). Re-check the
  self-contained install at any prefix (top-level `CLAUDE.md` § Build).
- **Versioning:** qorejs's rule is one version in the root `CMakeLists.txt`. While
  in-tree, QoreLog inherits it (`PROJECT_VERSION` when added as subdir) — no
  second number to bump. It gets its own only on repo split (§7).

## 6. qorejs side

- Root `CMakeLists.txt`: `add_subdirectory(lib/log)` stays; delete
  `lib/qt-bindings/lognet/` except a **shim** keeping the `qore:lognet` door:
  `qorejs_register_module` returning `{ NetworkBackend }` from the
  `QoreLog::Net` metaobject. `import Qore.LogNet` is dropped (§8).
- `QOREJS_BUILD_LOGNET` gates both the shim and `QORELOG_BUILD_NET`.
- `runtime-setup.cpp`, `Session` origin properties, `LogView`: no change.
- Docs: `docs/qorejs/14-logging.md` (new import name, C++ section),
  `lib/log/CLAUDE.md`, `lib/qt-bindings/CLAUDE.md` (plugin list), top-level
  `CLAUDE.md` (architecture bullets), `examples/log-*.js` if the URI changes.
- Buildroot: no new package while in-tree; verify the installed file list.

## 7. Later: separate repo (only with a non-qorejs consumer)

Move `lib/log/` out as-is; qorejs consumes it via git submodule or
`FetchContent` (pinned tag), Buildroot gets a `qorelog` `cmake-package` that
`qorejs.mk` depends on. QoreLog gets its own version + tags then.

## 8. Decisions (2026-10-21)

1. **Names**: C++ library `QoreLog` (`libqorelog.so`, `QoreLog::Core`,
   `libqorelog-net.so`, `QoreLog::Net`). QML URI stays **`Log`** (zero churn);
   network sink is **`import Log.Net`**.
2. **`import Qore.LogNet` is dropped**, no alias module. Update the in-tree users
   (`tests/test-lognet.qml`, examples). `require('qore:lognet')` keeps working
   through the qorejs shim (§6).
3. **The core depends on Qt Core only**: do all of §4.1. `libqorelog` links only
   `Qt6::Core`, origin tracking goes through the resolver hook, and the
   QML module installs the `qmlEngine` resolver.
4. **Scope**: all of §9, steps 1–6, in-tree. A separate repo (§7) stays deferred.

5. **C++ API polish** (decided in step 4): public types in `namespace QoreLog`;
   C++-only `QtMsgType` overloads for the filter setters; keep
   `LogCore::instance()`, no free functions. QML-internal types (`LogSingleton`,
   `Logger`, `CallbackBackend`) stay global — not public API.

## 9. Steps

Each step builds, keeps `tests/run-tests.sh` green, and is its own commit.

1. **Restructure in place**: move files into `core/` + `qml/`, export the core
   as a SHARED target, QML plugin links it. No API change. Verify one LogCore
   per process (`tests/test-log.sh`, lognet tests, `--serve` origin tests).
   ✅ 2026-10-21. `Logger`/`CallbackBackend` sit in `core/` (private headers)
   until step 2; the core links Qt6::Qml PUBLIC until then. Lognet links
   `QoreLog::Core` (no source-path include). Both log QML plugins now install via
   `install(TARGETS)` with an `$ORIGIN` RUNPATH to the lib dir
   (`qorelog_install_qml_plugin`) — `install(DIRECTORY)` copied the build-tree
   RUNPATH (still true for the other `Qore.*` plugins).
2. **De-JS the core** (§4.1): category cache, callback factory, origin
   resolver. Re-run `tests/tui/test-serve-origin.sh`,
   `test-logview-origin.sh`, `test-rung5-log.sh`.
   ✅ 2026-10-21. `libqorelog` links only Qt6::Core (no QJS/Qml symbols).
   Core API: `QLoggingCategory& LogCore::category(name)`,
   `static setOriginResolver(LogOriginResolver)`; `logger()` and
   `callbackBackend()` are gone from `LogCore`. `Logger` (+ its cache,
   `Logger::forName`) and `CallbackBackend` moved to `qml/`; `LogSingleton`'s
   ctor installs the `qmlEngine(obj)->property("logOrigin")` resolver.
3. **Network sink split** (§4.2) + qorejs `qore:lognet` shim; `Qore.LogNet` → `Log.Net`
   (§8) lands here.
   ✅ 2026-10-21. `lib/log/net` = `libqorelog-net.so` (`QoreLog::Net`, header
   `<qorelog/network-backend.h>`, no QML macros); `lib/log/qml-net` = `Log.Net`
   (`QML_FOREIGN`). `lib/qt-bindings/lognet` is now a plain `.so`
   (`libqore-lognet.so`, entrypoint only) with NO qmldir, so `import
   Qore.LogNet` fails "not installed". The `qore:` loader
   (`native-bindings.cpp`) and `tests/run-tests.sh` `// requires:` gained the
   matching fallback: no qmldir → `Qore/<Seg>/libqore-<name>.so`.
   `QOREJS_BUILD_LOGNET` sets `QORELOG_BUILD_NET`.
4. **Standalone build + install + package config** (§5); add a CI-ish check:
   configure `lib/log` alone against system Qt, build, install to a temp
   prefix, build `lib/log/examples/consumer/` (a tiny `find_package` app).
   ✅ 2026-10-21. `lib/log` builds standalone (`project(QoreLog)`, version read
   from the qorejs root `project()` — still one number). Options
   `QORELOG_BUILD_QML` / `QORELOG_BUILD_NET`. Exports `QoreLog::Core` / `::Net`
   (`find_package(QoreLog [COMPONENTS Net])`, `SameMinorVersion`); headers to
   `include/qorelog/`. Check: `lib/log/tests/check-standalone.sh` (not in
   run-tests — second full build). The qorejs install now also ships the
   headers + `lib/cmake/QoreLog/`. Standalone configure shows Qt's QTP0001 dev
   warning, same as in-tree; left alone (setting it changes the QML resource
   prefix).
5. **Native tests** (QtTest for core/filter/file/net, qml tests for the
   module); qorejs tests stay as integration coverage.
   ✅ 2026-10-21. `lib/log/tests/`: `tst_logfilter`, `tst_logcore` (incl.
   FileBackend), `tst_networkbackend`, `tst_logqml` (bare `QQmlEngine`, no
   QtQuick/qmltestrunner). `QORELOG_BUILD_TESTS` defaults ON standalone, OFF
   in-tree; `check-standalone.sh` runs them via ctest. §4.3 landed here:
   FileBackend header is now `# log opened`. Found + fixed: the first
   `Log.get(name)` from a session lost its origin — parenting the new `Logger`
   sent `ChildAdded` to a host-owned owner, and the origin event filter (which
   sees SENT events too) cleared the origin. Cached loggers are now
   unparented + `CppOwnership`. A QML `Timer` is host-attributed by design
   (driven by Qt's animation timer) — `tst_logqml` notes it.
6. **Docs** (§6) and wasm build check.
   ✅ 2026-10-21. `docs/qorejs/14-logging.md`: QoreLog intro, network sink
   section (`require('qore:lognet')` / `import Log.Net`), "From C++" section.
   Top-level `CLAUDE.md` architecture bullet. Buildroot: no change — the new
   headers/`lib/cmake/QoreLog` are dev files Buildroot strips from the target,
   and the package installs no staging. Wasm (`build-wasm`, emsdk) builds with
   the STATIC core + `Log` module; `QOREJS_WEB_SMOKE=1
   tests/tui/test-wasm-offline-start.sh` ALL PASS.
