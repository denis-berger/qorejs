# Modular qt-bindings — dynamically loadable per-Qt-module plugins

Status: design note. **Reverses a previously-fixed architecture decision** (see
"Scope change"). No version assignment.

## Why

The goal is **optional loading**: build one qorejs binary that depends only on
`Qt6::Core` + `Qt6::Qml`, and ship each separable Qt module's bindings as a
standalone `.so` plugin that is `dlopen`'d on demand. Today `qt-bindings` is one
static lib linking `Core`+`Qml`+`Network`+`DBus`+`Sql` straight into the binary,
so every qorejs hard-requires `libQt6Network`/`Sql`/`DBus` via `DT_NEEDED` even on
a lean Buildroot image that ships none of them — where it then won't even load.

Include a plugin in the image → the feature (and its Qt lib) is present; omit it →
it isn't, and the binary still starts. This is the **explicit dynamic-import**
route: scripts name the modules they use; the image's plugin set decides what's
available.

## Decisions (settled)

1. **Core stays implicit.** QtCore bindings (QFile, QProcess, QDir, QTimer,
   QCryptographicHash, …) remain **eager globals** — they're always linked, there
   is nothing to defer. No `require` for them.
2. **Optional modules are explicit, namespace-returning.** Network / Sql / DBus
   are loaded via `require('qore:network'|'qore:sql'|'qore:dbus')`, which returns a
   **namespace object** and installs **no globals**:
   ```js
   const { QTcpSocket, QUdpSocket } = require('qore:network');
   ```
3. **Names stay Q-prefixed** in the namespace (`QTcpSocket`, not `TcpSocket`) so
   the surface still reads as Qt's documented API, just scoped.
4. **`register-all.cpp` is no longer the single source of truth.** Base keeps a
   thin register-all for the eager Core globals; each optional plugin self-registers
   in its own entrypoint. CLAUDE.md's "single source of truth" wording is rewritten
   accordingly (see Scope change).
5. **QML base types stay host-registered**, only the three optional groups become
   QML plugins. **JS `require('qore:…')` resolves under the engine's existing QML
   import path** — one resolution path, no second config knob.

No back-compat shim: existing scripts/tests that use Network/Sql/DBus must add the
`require` line. (Acceptable — no external consumers yet.)

## Scope change (must amend `CLAUDE.md`)

CLAUDE.md lists under **Out of scope**: "plugin/dlopen-based modules". This plan
**intentionally reverses that for first-party binding plugins only** — dlopen is
permitted for the in-tree `Qore.*` groups shipped beside the binary; arbitrary
user-authored native modules remain out. Also rewrite: the "single source of
truth" line (decision 4), and the conventions/architecture sections to document
`require('qore:<name>')` + the `Qore.*` URIs. Add a V4 note: **V4 (Qt 6.8) has no
`globalThis`; reach the engine global via `(function(){return this})()`** (found
while prototyping; the same object `engine.globalObject()` writes to).

## What's actually optional (the split)

Only three Qt modules can leave the image — everything else is QtCore:

| Plugin | Links | Bindings | Access |
|---|---|---|---|
| **(base, in binary)** | `Core`+`Qml` | QFile, QSaveFile, QTemporary{File,Dir}, QDir, QFileInfo, QFileSystemWatcher, QStorageInfo, QTextStream, QIODevice, QProcess, QTimer, QSysInfo, QStandardPaths, QSettings, QCryptographicHash, QDateTime, QUrl, QRegularExpression, Worker, Keys | eager globals (unchanged); QML base types host-registered |
| **qore-network** | `Qt6::Network` | QTcp{Server,Socket}, QUdpSocket, QNetworkAccessManager/Request/Reply (+ future QHostInfo, QNetworkInterface, QSslSocket) | `require('qore:network')` / `import Qore.Network` |
| **qore-sql** | `Qt6::Sql` | QSqlDatabase, QSqlQuery | `require('qore:sql')` / `import Qore.Sql` |
| **qore-dbus** | `Qt6::DBus` | QDBusInterface | `require('qore:dbus')` / `import Qore.DBus` |

Base wrappers live in a `qt-bindings-base` static lib linked into the binary
(Core/Qml only). Plugins link `qt-bindings-base` + `qore-core` + their one Qt
module; shared enum/IO bases (`JsIoDevice`) stay in base for reuse.

## Plugin shape — one `.so`, two doors

Each group is a single shared object that is both:

1. **A QML module** via `qt_add_qml_module` (URI `Qore.Network`, declarative
   `QML_ELEMENT` types) — so `import Qore.Network` works natively in `.qml`,
   exactly the proven `Tui` model; the QML engine `dlopen`s it on import.

2. **A JS namespace provider** via a uniform exported entrypoint that **builds and
   returns** a namespace (it does *not* touch globals):
   ```cpp
   extern "C" Q_DECL_EXPORT
   QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker);
   ```
   Body = the per-group slice of today's `register-all.cpp`, but writing into a
   fresh `engine->newObject()` instead of `engine->globalObject()`:
   ```cpp
   QJSValue ns = engine->newObject();
   JsTcpSocket::setTracker(tracker);                  // wire async lifecycle
   ns.setProperty("QTcpSocket", engine->newQMetaObject(&JsTcpSocket::staticMetaObject));
   ns.setProperty("QUdpSocket", engine->newQMetaObject(&JsUdpSocket::staticMetaObject));
   // … enums via copyEnumsToJsValue onto the relevant ns members where needed.
   return ns;
   ```

`qt_add_qml_module(... SOURCES module-entrypoint.cpp ...)` carries the extra
entrypoint TU in the same target, so both doors ship in one `.so`.

## JS loader — `require('qore:<name>')`

Extend the CommonJS loader (`lib/qore-core/require.cpp`) to recognise a `qore:`
scheme that bypasses file resolution and calls a native-binding loader (new
`lib/qore-core/native-bindings.{h,cpp}`):

1. Validate `name ∈ {network, sql, dbus}`; map to plugin file
   `Qore/<Name>/libqore<name>plugin.so`, resolved under the engine's QML import
   paths (the same dirs `import` uses; host already adds `<exe-dir>/qml`).
2. **Cache by name** — a repeat `require('qore:network')` returns the cached
   namespace (QLibrary also refcounts the `.so`).
3. `QLibrary lib(path); auto fn = (RegisterFn)lib.resolve("qorejs_register_module");`
   — the `dlopen`; `libQt6Network` enters the process now via the plugin's
   `DT_NEEDED`. Missing file/symbol → `engine.throwError` with a clear message
   (`binding module 'sql' not shipped in this build`), thrown **at the `require`
   line** so scripts can `try { require('qore:sql') } catch { … }`.
4. `return fn(&engine, tracker);` — the namespace, cached and handed back to the
   script.

## QML door (`import Qore.Network`)

`.qml` mode has no `require`; the QML engine `dlopen`s the same `.so` via its
`QQmlExtensionPlugin` machinery and registers the declarative `TcpSocket`/… types.
The `extern "C"` entrypoint is unused on this path; the `QML_ELEMENT` registration
is. Host-agnostic, like `Tui` — runs under bare `qoreml` too.

## Worker threads

Each Worker runs its own `QQmlEngine` + `EventTracker`. Base globals register at
thread startup; the `qore:` loader is wired into the Worker engine so Worker code
can `require('qore:sql')` in its own thread (registration is per-engine; the `.so`
is already mapped, so the second load is a cheap refcount bump). The monolithic
`JsWorker::s_registrar` shrinks to base-only registration.

## CMake

- `lib/qt-bindings/CMakeLists.txt` → build `qt-bindings-base` (STATIC, Core+Qml),
  linked into `app/qorejs`; the host's link line **drops** `Qt6::Network/Sql/DBus`.
- New `lib/qt-bindings/{network,sql,dbus}/CMakeLists.txt`, each a
  `qt_add_qml_module` (URI `Qore.<Name>`) linking `qt-bindings-base` + `qore-core`
  + its one Qt module, output to `build/qml/Qore/<Name>/`.
- Per-group `option(QOREJS_BUILD_NETWORK "" ON)` etc. gate whether the plugin is
  **built/installed** — *not* whether the binary links it (it never does).
- `app/qorejs` main: `<exe-dir>/qml` is already on the import path (for Tui); the
  `qore:` loader reuses it.

## register-all / register-qml-bindings refactor

`register-all.cpp` shrinks to **base Core globals** only. The network/sql/dbus
blocks (incl. the `__qorejs_sql` helper and the `QSqlDatabase.addDatabase`/`drivers`
shims) move into each plugin's `qorejs_register_module`, writing into the namespace.
`register-qml-bindings.cpp`: the Core types (`Process`, `FileSystemWatcher`) stay
host-registered; the Network/DBus `qmlRegisterType` calls become declarative
`QML_ELEMENT` types inside their plugins.

## Buildroot

Add Kconfig options mirroring `QOREJS_BUILD_*`, each `select`-ing its Qt module
package (`BR2_PACKAGE_QT6BASE_SQL`, qt6 network/dbus features) only when enabled,
and installing the matching plugin `.so`. A minimal build installs just the base
binary + Core/Qml.

## Tests

- `tests/run-tests.sh`: add a `// requires: sql|network|dbus` directive; skip
  (don't fail) a test whose plugin isn't present in `build/qml/Qore/`.
- Existing Network/Sql/DBus `test_*` scripts: add the `require('qore:<name>')`
  line and switch to the namespace constructors.
- New `tests/test-binding-load.js`: `require('qore:network')` returns a namespace
  with `QTcpSocket`; `require('qore:bogus')` throws.

## Critical files

- `lib/qt-bindings/CMakeLists.txt` + new `network/`, `sql/`, `dbus/` subdirs.
- `lib/qt-bindings/register-all.cpp` → base Core globals only; new per-plugin
  `*-entrypoint.cpp`. `register-qml-bindings.cpp` → base QML types only.
- `lib/qore-core/require.cpp` (+ new `native-bindings.{h,cpp}`) — `qore:` scheme.
- `lib/qore-core/worker.cpp` — per-engine `qore:` loader; trim `s_registrar`.
- `app/qorejs/*-main.cpp` — drop non-Core Qt link deps; confirm import path.
- `CLAUDE.md` — Scope (dlopen now allowed for first-party plugins), single-source-
  of-truth wording, conventions (`require('qore:<name>')`, `Qore.*` URIs), V4
  quirks (no `globalThis`).
- `buildroot/package/qorejs/` — Kconfig options + conditional installs.

## Verification

1. `cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build -j`.
2. `ldd ./build/qorejs` shows **no** `libQt6Network/Sql/DBus` — only Core/Qml.
3. Full build: `tests/run-tests.sh` green, including the migrated Network/Sql/DBus
   tests (now `require`-based) and the new `test-binding-load.js`.
4. Slim build: move `build/qml/Qore/Sql/` aside; `require('qore:sql')` throws the
   clear "not shipped" error; non-SQL scripts and `ldd` are unaffected.
5. QML mode: a `.qml` doing `import Qore.Network` runs under both `qorejs` and the
   bare `qoreml` host (confirms the plugin is host-agnostic, like Tui).
