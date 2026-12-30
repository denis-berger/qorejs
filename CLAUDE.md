# qorejs — Qt6 JavaScript & QML runtime for embedded Linux scripting

A standalone `#!/usr/bin/env qorejs` interpreter built on Qt6 `QQmlEngine` (V4),
intended as a Python-replacement for system scripting on Buildroot-based
embedded targets (primarily RPi CM3+/CM4S). Zero marginal footprint on
systems already shipping Qt6 QML.

Area-specific rules live in nested `CLAUDE.md` files (loaded when you touch that
dir): `lib/qt-bindings/` (wrapper pattern, binding quirks, plugins, SQLite),
`lib/qore-core/`, `lib/qore-runtime/` (globals detail, REPL core, loader),
`lib/tui/`, `lib/log/`, `lib/wui/`, `app/qorejs/` (modes, REPL front-ends,
remote/WUI/wasm hosts). Previous monolithic version:
`plans/done/claude-md-2026-10-12.md`.

## Design principle

**The JS API surface is Qt's API surface.** Scripts use `new QFile(path)`,
`new QProcess()`, `QSysInfo.kernelVersion()`, signals via `.connect()`, etc.
Qt's documentation IS the qorejs scripting manual. No Python/Node-style
re-naming layer. The runtime adds only what JS/QML genuinely lacks
(`argv`, `__filename`, `exit`, `require`, `setTimeout`, `signalToPromise`).

## Scope

**Out**: sandboxing, JIT tuning, npm interop, TypeScript,
`QQmlApplicationEngine` (no QtQuick), arbitrary user-authored native/dlopen
modules. **Exception (settled, `plans/done/013-qt-bindings-modular.md`)**: dlopen IS
allowed for the in-tree first-party `Qore.*` binding plugins shipped beside the
binary (Network/Sql/DBus/Serial/HttpServer/LogNet/JLink/Bluetooth; LogNet is a
require-only shim over QoreLog::Net), so an image
ships only the Qt libs it uses.

## Architecture decisions (fixed)

Long-form rationale: `plans/done/claude-md-architecture-2026-10.md`.

- **Language**: C++20. **Build**: CMake >= 3.21. **License**: MIT.
- **Qt**: 6.5+, developed against 6.8. The qorejs **binary links only `Core` +
  `Qml`** (NOT `QtQuick`). Other Qt modules are linked only by the optional
  dlopen'd `Qore.*` plugins (`QOREJS_BUILD_*` CMake options, default ON).
- **Engine**: `QQmlEngine` (NOT `QJSEngine`; NOT `QQmlApplicationEngine`).
- **Class exposure**: `engine.globalObject().setProperty("QFoo",
  engine.newQMetaObject(&JsFoo::staticMetaObject))` per exposed Qt class.
- **Source layout: `lib/` (libraries) + `app/` (executables).** Each a
  self-contained CMake target, wired by `add_subdirectory`; sources globbed
  (`CONFIGURE_DEPENDS`); deps form a DAG.
  - **`libqore-core.so`** (SHARED) = the plugin contract, the ONE core surface a
    dlopen'd `Qore.*` plugin may touch: `event-tracker`, `promise`, `js-call`,
    `js-args`, `hard-exit`, `gc-pin`, `js-io-device`, `register-util`, header-only `js-bytes` and `accept-guard`. Plugins LINK it (shared state).
  - **`qore-runtime`** (STATIC host layer): timers, require/ESM, worker,
    `Session`, runners, exit, signals, native dlopen loader. Ties core +
    `qt-bindings` onto a `QQmlEngine` via `installRuntimeOn`/`makeRuntime`.
    `qore-runtime → { qt-bindings → libqore-core.so }`; `app/qorejs → qore-runtime`.
  - Embedding: link `qore-runtime`, call `installRuntimeOn` (`examples/embed/`).
  - `app/qoreml` links Qt only; `app/qorejs-ca` is a qorejs script (private
    CA via the openssl CLI), copied/installed beside qorejs. Standalone QML plugins (zero qore-core):
    `lib/tui`, `lib/tui-qml`, `lib/log`, `lib/qore-qml`, `lib/wui`, pure-QML
    `lib/log-view` (`import LogView`), `lib/cli-web` (`import CliWeb`).
  - **`lib/log` = QoreLog**, a reusable Qt library (`plans/done/029-log-library.md`):
    SHARED `libqorelog.so` (`QoreLog::Core`, Qt Core only, the ONE process-wide
    `LogCore`), `libqorelog-net.so` (`QoreLog::Net`), QML modules `Log` /
    `Log.Net`; builds standalone with `find_package(QoreLog)`.
- **TUI is a standalone QML module** (`lib/tui/`, `import Tui`); qorejs and qoreml only
  add `<exe-dir>/qml` + `$QML_IMPORT_PATH` to the import path, do NOT link it.
  `qoreml` = bare `QCoreApplication` + `QQmlEngine`, no globals.
- **The `Qore` URI**: (a) `Process`, `FileSystemWatcher` (the watcher retains the
  `EventTracker`, a process only pins itself) registered imperatively by qorejs, dual-exposed `new QProcess()` / `Process {}`;
  (b) stateless singletons `Sys`/`Crypto`/`Bytes`/`Fs` in `lib/qore-qml`, aliased
  to bare JS globals; (c) optional `Qore.<Name>` plugins with two doors:
  `import Qore.<Name>` AND `require('qore:<name>')`. Details:
  `lib/qt-bindings/CLAUDE.md`.
- **Event loop**: `QCoreApplication::exec()` always runs. Exit via `exit(code)`,
  or auto-quit when top-level done AND `EventTracker` refcount is zero. Each
  wrapper increments tracker while a signal-promise / long op is pending.
- **Error model**: wrapper arg validation calls
  `engine.throwError(QJSValue::TypeError, msg)`. Uncaught top-level exception
  ⇒ stack to stderr, exit 1.
- **Module loader**: CommonJS `require(path)`: relative to caller, then
  `QOREJS_PATH`, then `<exe-dir>/../lib/qorejs/js`, then `/usr/lib/qorejs/js`.
  Shipped `lib/*.js` install as `<that dir>/qorejs/<name>.js` →
  `require("qorejs/<name>")`. `qore:<name>` dlopens a plugin.
  Details: `lib/qore-runtime/CLAUDE.md`.
- **Binary data**: `QByteArray` ⇄ JS `ArrayBuffer`. V4 overrides
  `ArrayBuffer.prototype.toString()` to UTF-8. NOT reliable for a `QByteArray`
  nested in a `QVariantMap`.

## Script modes

```
qorejs <script.js|.qml|.mjs> [args...]   # JS / QML (QQmlComponent) / ESM (importModule)
qorejs -e '<code>'                        # eval one-liner
qorejs -i                                 # REPL
qorejs --serve | --remote-ui | --serve-state | --remote-state | --serve-web | --discover ...
```

Remote/WUI modes and REPL front-ends: `app/qorejs/CLAUDE.md`. All modes share
ONE `QQmlEngine` (plus per-connection `Session` engines in serve hosts):
- `.qml` can `import "file.js" as Alias`. Host-portable: drive the final
  `Qt.exit(0)` from a zero-interval `Timer`, not `Component.onCompleted`.
- **Plain JS can launch a modal QML/TUI and resume**: `Qt.createComponent(url)`
  / `createObject(null, props)` / `destroy()`; await via
  `signalToPromise(dlg, "done")` (resolves with arg LIST — unwrap `[0]`).
  Dialog rules: never `Qt.quit()` (signal instead); funnel every close path
  through one `Popup.onClosed` ⇒ exactly one `done`. Resolve paths via
  `__dirname`, not `Qt.resolvedUrl`. See `examples/tui-dialog.js`.

## Runtime globals

`argv`, `__filename`, `__dirname`, `exit(code=0)`, `require`, `setTimeout`/
`setInterval`/`clearTimeout`/`clearInterval`, `signalToPromise(obj, sig)`,
`onSignal(posixSig, cb)`, `importModule(path)`, `addImportPath(dir)`,
`importPaths()`, `Session`, `repl`; host-specific `tui`, `WasmFs`, `WasmPage`
(feature-detect with `typeof`). Full signatures: `lib/qore-runtime/CLAUDE.md`.
`console`, `Qt.*`, property bindings come from QQmlEngine — do not duplicate.

## Writing JS for V4 (quirk numbers per `plans/014-v4-quirks.md`)

Binding/runtime/TUI quirks are in the nested `CLAUDE.md` files. Any JS:
- **#2 No `async`/`await`** — `.then()` chains. **#37 No object spread** —
  `Object.assign`. **#32 No `globalThis`** — `(function(){return this})()`.
  Array spread, arrows, template literals, `?.`, `??` work.
- **#3** `.connect(fn)` handlers get ALL args of a multi-arg signal; in QML use
  explicit formal params (`onSig: (a,b) => ...`).
- **#7** `exit()` is deferred; code after it still runs. `exit(1)` in a test
  client must be followed by `return`. **#6** first `exit()` wins.
- **#17** Throws inside `.then()` are silently swallowed — end chains with an
  explicit `exit(0)` or terminal `.catch`.
- **#9** Global mutation (`X=`, top-level `var`) reaches the engine global.
- **#10** `QStringList` return is not `Array.isArray` (has `Array.prototype`).
- **#38** No TDZ for writes from a closure (a ReferenceError since Qt 6.12.1): a handler assigning a `let`
  before its declaration runs is silently reset by it — declare state above
  anything that can emit synchronously (`agent.start()`).
- **#39** `importModule()` of a file already `require()`d would segfault V4;
  qorejs refuses it with a TypeError — load each file with ONE loader.
- **#42** (C++) `QQmlContext::setContextProperty()` on a running engine can crash
  the collector — use `WuiSlot::setName`, or a context object (`TuiSkinHost`).

## Conventions

- **C++ style**: 4-space indent, Qt naming (`camelCaseMethods`, `m_`).
  No exceptions — surface failures via `engine.throwError` or rejected promises.
- **Don't shadow `Qt.*`** or **`console`**.
- **No QtQuick** — verify with `ldd`.
- **QML imports: no version number — ever** (`import Tui`, `import QtQml`).
  When editing a file with versioned imports, remove the version in the same
  commit.
- **In QML, use `Qt.exit(code)`**, NOT the qorejs `exit()` global (QML modules
  must run under `qoreml`, which defines no globals).
- **Examples are framework stress-tests.** When an example needs something the
  TUI framework lacks, extend the framework rather than working around it.
- **Docs layout**: `README.md` = where qorejs comes from and what it does; user
  docs in `docs/qorejs/`, `docs/tui/`, `docs/wui/`, contributor docs in
  `docs/internals/`; `plans/` = active design notes (executed ones in
  `plans/done/`); `CLAUDE.md` = architecture record.
- **A code sample in the docs has to load**: extract it and run it. A new mode, module
  or plugin goes into the tables too (`docs/qorejs/02`, `04`, `06`, `docs/internals/README.md`, `01`).
- **Plans are numbered** `NNN-<name>.md`, one sequence across `plans/` and
  `plans/done/`, by creation order. New plan = highest number + 1; the number
  never changes, also not on the move to `done/`.

## Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo   # -DCMAKE_INSTALL_PREFIX="$HOME/.local" for sudo-free install
cmake --build build -j
./build/qorejs examples/hello.js
```

Install is self-contained at any prefix (RPATH pins `libqore-core.so`; qorejs
and qoreml add `<exe-dir>/../<libdir>/qt6/qml` to the import path). Buildroot: `buildroot/`
is an external tree with `qorejs` and the packages Buildroot lacks (`yoga`, `qt6httpserver`,
`qt6connectivity`; checksums for one Qt version). Never build in the source folder: the
globs would take generated files.

## Git & releases

- **Commit on the current branch** — no branch-before-commit reflex. But
  **always ask before committing**.
- **No trailers** in commit messages and PR bodies: no `Co-Authored-By`, no
  `Claude-Session`, nothing the owner did not ask for. Commits carry the GitHub
  noreply address (`user.email` of this clone, not the global one).
- **`origin`** is `github.com/denis-berger/qorejs`, public since 2026-12-29. A pushed `v*` tag
  starts a release and publishes the demo page: push tags only when asked to.
- **Version: single source of truth is `CMakeLists.txt` `project(... VERSION
  x.y.z)`**; never hardcode. Release: (1) bump CMake `VERSION`; (2) update
  `buildroot/package/qorejs/qorejs.mk` `QOREJS_VERSION`; (3) `git tag vX.Y
  <commit>` (lightweight); (4) push the tag: `.github/workflows/release.yml`
  builds amd64/arm64/armhf `.deb`s into a DRAFT release (`packaging/`,
  `cmake/packaging.cmake`; a plugin's Qt lib goes in its `Recommends`). QML
  modules install via `qore_install_qml_module()`, never `install(DIRECTORY)`
  of a `.so` (keeps the build-tree RUNPATH). The same tag publishes the demo page
  (`site/`): `.github/workflows/pages.yml`, `packaging/ci-site.sh`.

## Testing

`tests/run-tests.sh [-j N] [-t SECONDS] [-v] [name...]` runs `test-*.{js,mjs,qml,sh}` of
`tests/` and `tests/tui/` with `$QOREJS_BIN` (default `build/qorejs`), 8 at a time, expects
exit 0. In the first five lines: `args: ...`, `requires: <plugin> ...` (after `//` or `#`).
- A test that cannot run prints `SKIP: <reason>` and exits with 0. No fixed ports, no fixed
  names in `/tmp`, no `../build/qorejs`: `$QOREJS_BIN`, in JS `/proc/self/exe`.
- Without a UTF-8 locale (a bare container) Qt warns on stderr and Tui draws in ASCII; the
  runner then sets `LC_ALL=C.UTF-8`. A test started by hand needs the same.
- A shell test that types into a program sources `tests/helpers/pty.sh` and goes on in Python with
  `Program` (`tests/helpers/terminal.py`): `send()`, `wait()`, `finish()`. No fixed sleeps.
- A shell test with `script(1)` sources `tests/tui/script.sh`, which fails it when the program
  does not exit with 0.
- `lib/test.js` = sync CommonJS test framework
  (`ok`/`equal`/`deepEqual`/`throws`/`match`/`run`/`summary`); `summary()` exits, nothing
  asynchronous may come after it.
- A new example goes into `examples/README.md` (`test-docs.js`) and, if a script, into
  `test-examples.js`. V4 regression suite: `tests/test-v4-quirks.js`.
- Real browsers are opt-in: `QOREJS_WEB_SMOKE=1`, `QOREJS_BROWSER=firefox` for those that use
  `tests/tui/browser.sh`.
- CI: `.github/workflows/ci.yml` on every push to `master` (amd64, a build without plugins,
  QoreLog's own suites); `release.yml` on a tag; `homebrew.yml` weekly and by hand, the suite on
  Homebrew's Qt, the newest (`packaging/ci-homebrew.sh`).

## Open topics

Status + full findings live in each plan's "Status record". Binding rules are
in the nested `CLAUDE.md` of the affected dir.

- Global code review — `plans/030-global-review.md` — DONE (2026-12-26), what it left for plans of their own too (031, 032)
- TUI `Repeater` that keeps its delegates (arrays, `keyField`, as in Wui; `lib/keyed-list`) — `plans/done/032-repeater-keeps-delegates.md` — DONE (2026-12-27)
- `Qore.DBus` typed values, timeout, sender, own signals — `plans/done/031-dbus-typed-values.md` — DONE (2026-12-27); arrays of structs (`a(sv)`) when something needs them
- WUI local home (wasm host, pairing, wss) — `plans/027-wui-local-home.md` — open: §6 per-device public certs (DNS-01), discovery from a browser page; BLE seam (§8.3, `--ble`, `?ws=ble:`) phone-checked (2026-11-01); `Remote` link state + `--ble-phy` / `Remote.requestPhy()` (2026-11-02); connect stall = AX210 TX hold after each connection update, triggered by rediscovery from two BlueZ Database Hash bugs — patched, reconnect → first write 1.1 s (2026-11-29); redial backoff 250 ms → 3 s; survives bluetoothd restart; next: upstream/Buildroot BlueZ patch
- WUI native client — `plans/028-wui-native-client.md` — IDEA
- WUI as a web application (behind Apache/nginx, `--shared-state` for all tabs) — `plans/033-wui-web-app.md` — slices 1-5 done (2026-12-28): `QOREJS_PUBLIC_URL`, `QOREJS_TRUSTED_PROXY`, `QOREJS_PROXY_USER_HEADER`, `docs/wui/deploy.md`; `--shared-state`, `import State` (alias `Device`); first paint waits for its calls; `examples/wui/tickets/`; one change to 100 tabs: 0.07-0.27 s (`tests/tui/wui-fanout-probe.sh`); slice 6, a subpath, when needed
- WUI demo on GitHub Pages (wasm engine, gallery, playground, two users) — `plans/034-wui-github-pages.md` — slices 1-5 done (2026-12-28): `site/`, `build-wasm/pages/`, `packaging/ci-site.sh`, `pages.yml`, playground, two panes on one shared document, Traffic view, `examples/wui/{poll,thermostat}/`; published with v0.15.1 (2026-12-29); slice 6: `settings/`, `cli-admin`, `field-log`, command line and REPL (`site/{cli,repl}.qml`, 2026-12-30) done, Safari and a phone open
- TUI in a browser (`Terminal` element for WUI, TUI on the demo page, `--serve-web` for a `Screen`) — `plans/035-tui-in-browser.md` — slices 1-3 (`Terminal`, `examples/wui/terminal/`; TUI in the wasm build with `packaging/yoga-wasm.sh`, two tabs on the demo page; the thermostat's third face) and 4 (`--serve-web` for a `Screen`, `app/qorejs/web-screen.qml`) done (2026-12-28), checked in Chrome, Firefox and Android Chrome; open: Safari
- Homebrew, qorejs on macOS — `plans/036-homebrew-macos.md` — a tap, built against Homebrew's Qt (always the newest); Linux first, then macOS; slice 1, the suite on Homebrew's Qt (6.12.1) in CI, written and run by hand (2026-12-30), not yet on GitHub; next: slice 2, the tap
- Less code, fewer comments — `plans/done/037-simplification.md` — DONE (2026-12-30), rules for comments in it; `scripts/comment-only.py` proves that a change touches comments only
- WUI — `plans/020-wui.md` — §9 fully decided; capability elements §9.12a complete: `Clipboard`, `Notification`, `SoundEffect`, `PositionSource` + acting-viewer routing, dashboard alarms, field log (2026-12-17); all phone-checked (2026-12-19); §9.19a vocabulary: SVG (parent-inherited namespace) + `Details`/`Progress`/`Meter`/`Fieldset`/… (2026-12-19)
- `Qore.Bluetooth` — `plans/025-bluetooth.md` — central validated (phone); beacons TX/RX incl. LE Coded (`lib/bluez-advertisement.js`) and GATT server (`lib/bluez-gatt.js`) over BlueZ D-Bus (2026-10-19), phone-checked (2026-10-20); pairing agent (`lib/bluez-agent.js`), phone-bonded (2026-10-21); QML/JS elements `LEAdvertisement` / `GattServer` / `PairingAgent` (2026-10-21)
- Remote QML/TUI + authz — `plans/009-tui-remote.md`, `plans/021-remote-authz.md`
- Terminal abstraction — `plans/011-tui-terminal-abstraction.md` — thread-per-connection remaining
- Hierarchical CLI — `plans/018-hierarchical-cli.md`
- Log library extraction (Qt-only core as reusable lib) — `plans/done/029-log-library.md` — DONE in-tree (2026-10-21); separate repo (§7) deferred
- RTT CLI — `plans/023-rtt-cli.md`
- V4 quirks — `plans/014-v4-quirks.md` — re-probe every Qt bump, esp. #2
- Scaling `plans/008-tui-scaling.md`, widgets `plans/006-tui-additional-widgets.md`, LSP `plans/004-tui-lsp.md`
- Deferred: Modbus/CAN (Qt SerialBus); user-facing `exit.hard(code)`
