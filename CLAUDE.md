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

- **Language**: C++20.
- **Build**: CMake >= 3.21.
- **Qt**: 6.5+. The qorejs **binary links only `Core` + `Qml`** (NOT
  `QtQuick`); `Network` / `DBus` / `Sql` / `SerialPort` / `HttpServer` are linked only by the
  optional dlopen'd `Qore.*` plugins (gated by `QOREJS_BUILD_*` CMake options,
  default ON), not by the binary. Developed against 6.8 — V4 quirks below were
  observed on that build.
- **License**: MIT.
- **Engine**: `QQmlEngine` (NOT `QJSEngine` — for free `Qt` namespace,
  `qmlRegisterType` for declarative types, property bindings; NOT
  `QQmlApplicationEngine` — too heavy, pulls QtQuick assumptions).
- **Class exposure**: `engine.globalObject().setProperty("QFoo",
  engine.newQMetaObject(&JsFoo::staticMetaObject))` for every exposed Qt
  class. Wrappers add `Q_INVOKABLE` constructors that stock Qt classes
  lack. One wrapper per pair of files under `lib/qt-bindings/`.
- **Source layout: `lib/` (libraries) + `app/` (executables).** Each is a
  self-contained CMake target owning its own `CMakeLists.txt`, wired by
  `add_subdirectory` from a thin top-level file; sources are globbed
  (`CONFIGURE_DEPENDS`). Dependencies form a DAG. **`libqore-core.so`** is a
  SHARED "plugin contract" — the ONE qorejs core surface a dlopen'd `Qore.*`
  plugin may touch: `event-tracker`, `promise`, `hard-exit` (header-only), plus
  the helpers formerly in `qt-bindings-base` (`js-io-device`, `register-util`,
  now absorbed here). Qt-only deps → loads in any host; plugins LINK it instead
  of embedding the objects (one copy, shared state). `app/qorejs` links
  `qore-runtime`, the STATIC host layer that holds the host machinery (timers,
  require/ESM loaders, worker, runners, exit, signal-handler, the native dlopen
  loader) AND is the one target that knows BOTH `libqore-core.so` and
  `qt-bindings`, tying them onto a `QQmlEngine` via
  `installRuntimeOn`/`makeRuntime`. So `qore-runtime → { qt-bindings →
  libqore-core.so }`; `app/qorejs → qore-runtime`; `app/qoreml` links Qt only;
  `lib/tui` + `lib/tui-qml` + `lib/log-view` + `lib/wui` + `lib/cli-web` are
  standalone QML plugins (`lib/log-view` is pure-QML — `import LogView` —
  composing `Tui` + `Log`, no C++; `lib/cli-web` likewise — `import CliWeb` —
  composing `Wui` over a `lib/cli.js` core). (Moving `worker` into
  `qore-runtime` — which already links `qt-bindings` — makes the
  `JsWorker::s_registrar` cycle-breaker redundant; it is kept for now but no
  longer load-bearing.) A third-party Qt app embeds the runtime by linking
  `qore-runtime` and calling `installRuntimeOn` (see `examples/embed/`), without
  pulling in `app/qorejs`'s `main()`.
- **TUI is a standalone QML module.** The `lib/tui/` widget set is built by
  `qt_add_qml_module` (`lib/tui/CMakeLists.txt`) into a self-contained, dynamically
  loadable `Tui` plugin (`build/qml/Tui/`), installed to the Qt QML import
  path. Types use declarative `QML_ELEMENT`/`QML_NAMED_ELEMENT` macros (not
  imperative `qmlRegisterType`). It has ZERO dependency on qorejs core, so ANY
  QML host (`qml`, `qmlscene`, qorejs) can `import Tui 1.0`. qorejs is just a
  host: it adds `<exe-dir>/qml` (and Qt's standard `$QML_IMPORT_PATH`) to the
  engine's import path and imports the plugin like everyone else — it does NOT
  link it.
  `qoreml` (`app/qoreml/qoreml-main.cpp`) is the minimal sibling host: a bare
  `QCoreApplication` + `QQmlEngine` runner linking only `Core`+`Qml` (no
  QtGui/QtQuick, no system bindings, no JS globals) — the leanest way to run a
  `Tui` (or any non-QtQuick) `.qml`. Same engine as qorejs, minus the batteries.
  Caveat: the stock `qml`/`qmlscene` tools link QtGui; on a headless box set
  `QT_QPA_PLATFORM=offscreen`, and prefer `qml` over `qmlscene` (the latter
  forces a window, unsuitable for a terminal root).
- **The `Qore` URI has two halves, and `Qore.*` are separate plugins.** (a)
  The remaining QtCore async-lifecycle bindings (`Process`, `FileSystemWatcher`)
  retain qore-core's `EventTracker`, so they're registered **imperatively by
  qorejs** (`lib/qt-bindings/register-qml-bindings.cpp`) and are effectively
  qorejs-only. Dual-exposed: `new QProcess()` in JS (via `register-all.cpp`),
  `Process {}` in QML after `import Qore` (Q-dropped names). (b) Stateless
  system-scripting **singletons** (`Sys`, `Crypto`, `Bytes`, `Fs`) live in the
  host-agnostic `lib/qore-qml` plugin (`qt_add_qml_module`, pure QtCore+Qml,
  zero qore-core — loads in any host like `Tui`). qorejs aliases the *same*
  singleton instances to bare JS globals via a throwaway `import Qore` component
  in `engine-setup.cpp` (`aliasQoreSingletons`): one backing object, two seams.
  The two halves coexist on the same `Qore` URI without conflict. (c) The
  **optional Qt modules now live in dlopen'd `Qore.*` plugins** —
  `Qore.Network` (Tcp/Udp sockets, TLS/`QSslSocket`, NAM/HTTP, QHostInfo, QNetworkInterface),
  `Qore.Sql` (QSqlDatabase/QSqlQuery), `Qore.DBus` (QDBusInterface + service-side
  `DBusConnection` export),
  `Qore.Serial` (QSerialPort), `Qore.HttpServer` (QHttpServer — HTTP endpoint:
  route handlers over `get`/`post`/`put`/`del`/`patch`/`head`/`options`;
  handlers may be sync OR return a Promise (async — the connection stays open
  until it settles, a rejected Promise → 500, via a functor that always returns
  `QFuture<QHttpServerResponse>`); `<arg>` path captures arrive as extra handler
  args + `req.params`; `serveStatic(dir, urlPrefix, fallback)` serves files for
  unmatched paths via a missing-handler, so explicit routes win (`fallback` = a
  single-page-app file for a navigation — `Accept: text/html` — to a path with
  no file; assets still 404); `stream(method, path,
  handler)` gives the handler a chunked responder — `res.writeHead`/`write`/`end`
  — for incremental streaming, `<arg>` captures like `route`; `ws(path, handler)`
  registers a WebSocket endpoint (QWebSocket via `addWebSocketUpgradeVerifier` +
  `newWebSocketConnection` — only registered paths upgrade), `handler(socket)`
  gets a wrapper with `send`/`ping`/`close(code,reason)` +
  `message`/`binaryMessage`/`pong`/`closed(code,reason)` signals; the plugin also
  ships the outbound client `WebSocket` — `open`/`send`/`ping`/`close` +
  `connected`/`message`/`binaryMessage`/`pong`/`closed`/`error`, so the plugin
  links `Qt6::WebSockets`; `listenTls(certFile, keyFile, host, port, keyAlgo,
  passphrase)` binds a `QSslServer` from PEM cert+key for HTTPS/wss, linking
  `Qt6::WebSockets`+SSL). Each is one `.so`, two
  doors: declarative
  `QML_NAMED_ELEMENT` types for `import Qore.Network` (host-portable, runs under
  bare `qoreml`) AND an `extern "C" qorejs_register_module(engine, tracker)`
  entrypoint the qorejs `require('qore:network')` loader dlopens
  (`lib/qore-runtime/native-bindings.*`). The async-type tracker IS portable across
  this boundary (the entrypoint receives the tracker pointer), closing the
  migration that `plans/done/js-additional-bindings.md` had deferred.
- **Event loop**: `QCoreApplication::exec()` always runs. Scripts exit via
  explicit `exit(code)`, or auto-quit when top-level finishes AND
  `EventTracker`'s async refcount is zero. Each binding wrapper increments
  the tracker while a signal-promise or long-running op is pending.
- **Error model**: argument validation in wrappers calls
  `engine.throwError(QJSValue::TypeError, msg)`. Top-level uncaught
  exceptions print stack to stderr and exit 1.
- **Module loader**: CommonJS `require(path)`. Resolution: relative to
  caller, then `QOREJS_PATH` (colon-separated), then `/usr/lib/qorejs/js`.
  `.js` and `.json` only. Cache by realpath. The `qore:<name>` scheme
  (`require('qore:network'|'sql'|'dbus'|'serial'|'httpserver')`) bypasses file resolution and
  dlopens the first-party `Qore.*` binding plugin under the engine's QML import
  paths, returning a namespace of Q-prefixed constructors and installing no
  globals; a missing plugin throws at the `require` site. See
  `lib/qore-runtime/native-bindings.*`. A `qrc:/` or `:/` request likewise
  bypasses file resolution and loads straight out of Qt resources (cache key =
  the `:/` path, `__dirname` = e.g. `:/qorejs`) — how the embedded
  `--serve-state`/`--remote-state` hosts reach `lib/device-proxy.js` with no
  install path or source tree. `importModule` has no such branch.
- **Binary data**: `QByteArray` auto-converts to JS `ArrayBuffer`.
  `ArrayBuffer.prototype.toString()` is overridden by V4 to return UTF-8.
  Writing accepts `ArrayBuffer` (auto-converts back to `QByteArray`).

## Three script modes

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
qorejs --serve-web <app.qml> [host:port] [--web-root <dir>] [--broadcast]
                                             # WUI: a `import Wui` document rendered by
                                             #   browsers, one Session per tab (resumable
                                             #   for QOREJS_WEB_GRACE s), or one shared
```

All modes share the same engine instance and binding globals.

**Cross-mode composition works because there is ONE `QQmlEngine`.** Two
consequences, each with an example + test:
- **A `.qml` document can `import "file.js" as Alias`** (native QML JS-resource
  import). qorejs loads `.qml` from a real `file://` URL
  (`qml-runner.cpp`: `setData(src, QUrl::fromLocalFile(abs))`), so relative JS
  resolution behaves as in any QML host — no qorejs machinery involved. See
  `examples/qml-import-js.qml` + `examples/lib/qml-helpers.js`
  (a `.pragma library`), `tests/test-qml-import-js.qml`. (Host-portable caveat:
  drive the terminating `Qt.exit(0)` from a zero-interval `Timer`, not
  `Component.onCompleted` — under bare `qoreml` an exit issued during component
  creation is a no-op, quirk #7, and the process hangs.)
- **A plain JS script can launch a modal QML/TUI and resume** — the "modal, then
  resume" pattern. Qt's own loader builtins are reachable from JS unchanged
  (`Qt.createComponent(url)` / `component.createObject(null, props)` /
  `obj.destroy()`); no binding needed. A dialog is a fullscreen `Tui` `Screen`
  with a modal `Popup`; the host awaits its result via `signalToPromise(dlg,
  "done")` (resolves with the signal's **arg list** — unwrap `[0]`; multi-arg
  signals work fine on 6.8.2, see quirk #3), then `dlg.destroy()`s it. Destroying a
  `Screen` runs `~TuiScreenBase`, which restores the terminal AND drops it from
  the screen registry `s_screens` (`tui-screen-base.cpp`, the relaxed
  one-controlling-terminal guard), so a **second** popup opens afterward. Two rules for such a dialog: (1) it must **never call
  `Qt.quit()`** (that ends the host process, not just the dialog) — signal
  completion instead and let the host tear it down; (2) funnel every close path
  (OK/Cancel/Esc/click-outside) through one `Popup.onClosed` so the host always
  gets exactly one `done`. Resolve the `.qml` path via `__dirname` (not
  `Qt.resolvedUrl`, which anchors on the CWD). Uses `.then()` chains, not
  `async`/`await` (quirk #2). See `examples/tui-dialog.js` + `examples/dialog.qml`,
  `tests/test-tui-dialog.sh` (pty-driven).

The `-i` REPL has **two front-ends over one shared `Repl` core**, chosen by
whether stdin AND stdout are a TTY. **Interactive TTY → Tui front-end**
(`app/qorejs/repl-tui.qml`, an `InlineRegion { Input {} }` embedded as
`qrc:/qorejs/repl-tui.qml`, launched by `runReplTui`): real line editing
(cursor/Home/End/Backspace plus Emacs/readline chords — Ctrl-A/E/B/F/U/K/W —
implemented in the `Input` widget), **Up/Down history** persisted JSON-per-line
to `$HOME/.config/qorejs/history`, **Ctrl-R reverse-incremental search** (host-
owned in `repl-tui.qml` — the `Input` stays REPL-unaware; the query is typed in
the Input, each distinct match echoes to the transcript, Ctrl-R cycles older,
Enter recalls, Esc/Ctrl-G aborts), multi-line continuation, scrollback
transcript.
**Piped/non-TTY → cooked-mode reader** (`app/qorejs/repl-mode.*`): lines through
a `QSocketNotifier`, terminal line-discipline editing only (no arrows/history),
the fallback that keeps tests pipe-friendly. Both are event-loop-native: async
output (timers/promises/signals) interleaves and `exit()`/`Qt.quit()` work; EOF
(Ctrl-D / closed pipe) abandons pending async like Node. Multi-line blocks
continue under a `... ` prompt via brace/paren/bracket balancing. Dot-commands:
`.exit`, `.help`. Evaluation lives in the shared `Repl` core
(`lib/qore-runtime/repl.*` — a `QObject` with `Q_INVOKABLE evaluate`,
`evaluateLogged`, and `isComplete` so both front-ends share the balancer). The
Tui front-end drives history off two generic `Input` signals
(`upPressed`/`downPressed`) and quits on Ctrl-D via the Screen's `keyPressed`,
keeping the host-agnostic `Tui` plugin REPL-unaware. The TUI `keyEvent` virtual
takes a `const tui::KeyEvent&` (`{ key, modifiers, text }`) — so C++ widgets can
act on chords (the `Input` readline keys) and the struct can grow new fields
without re-churning every override; QML still reads modifiers from the Screen's
`lastModifiers` property + `Mod.*`.
The Tui front-end also hosts a **modal TUI launched from a REPL line** — the
`tui` global (see the "TUI from the REPL" open-topics entry): a submitted line
calls `tui.open(url, props)`, the prompt is swapped for a fullscreen document in
the SAME engine (so it sees whatever was built at the prompt), and its
`done(result)` settles the promise and restores the prompt.
Tests: `tests/test-repl.sh` (cooked-mode) + `tests/test-repl-tui.sh` (pty-driven
Tui) + `tests/tui/test-repl-modal.sh` (pty-driven modal). TAB completion LANDED: the `Input` emits a generic `tabPressed` signal
(delivered only when the host sets `acceptsTab: true`, mirroring `upPressed`/
`downPressed`), and the Tui front-end drives `repl.complete(text, cursor)` — a
front-end-agnostic `Repl` core method returning `{start, prefix, common,
candidates}` that completes against the global object or a dotted base's members,
extending the common prefix inline and listing candidates in the transcript when
ambiguous. Deep Qt meta-object method walk LANDED: `complete()` recovers the
`QMetaObject` for a wrapped class (`isQMetaObject()`/`toQMetaObject()`) or
instance (`isQObject()`/`toQObject()`→`metaObject()`) and surfaces public
non-constructor methods, readable properties, and enum type names — so
`QFile.<TAB>` → `open`/`close` and `f.<TAB>` on a `new QFile` instance both
work. Inherited `QObject` members are intentionally included (the prefix filter
handles the common case). **Signature help LANDED:** `Repl::signature(text, cursor)` — when the
Tui front-end's TAB yields no identifier completion (the cursor is inside a
call), it scans back for the enclosing unmatched `(` (paren-depth), parses the
dotted callee before it, resolves the base's `QMetaObject`, and lists matching
public `Method`/`Slot` overloads as `typeName methodSignature()` (e.g.
`f.open(` → `bool open(int)`; the innermost call wins when nested). A bare global
class callee (`new QFile(`) instead lists the class's public constructors
(`QFile()`, `QFile(QString)`), rebranded with the typed name — constructors live
in a separate meta-object table (`constructorCount`/`constructor`), and moc names
them after the C++ class. moc
normalizes types (`qint64`→`qlonglong`, `const QByteArray&`→`QByteArray`) and
drops parameter *names*, so signatures are type-only. Plain JS functions have no
typed signature in V4 → empty (TAB stays silent, as before). Candidate listings
are `ls`-style column-formatted (`fmtColumns` in `repl-tui.qml`): each column is
only as wide as its own widest entry (2-space gap) and the column count maximizes
to fit `InlineRegion.columns`, so one long name widens only its column.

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
Session                                 // isolated QQmlEngine on THIS thread + tracker (quirk #22):
                                        // new Session() -> .valid/.errorString/.loaded,
                                        // compile(url), load(url, props), evaluate/evaluateLogged/
                                        // isComplete/complete/signature (Repl forwarders),
                                        // get/set/invoke/on(signal, cb), destroy().
                                        // NO QJSValue crosses the seam (all QVariant); no exit
                                        // global inside; live-engine cap QOREJS_MAX_SESSIONS (16)
tui                                     // ONLY under `qorejs -i` on a TTY (Tui front-end):
                                        // open(url[,props])->Promise launches a fullscreen modal
                                        // TUI over the live engine state, close(), busy().
                                        // Absent elsewhere — feature-detect with `typeof tui`.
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

These cost real time to discover; reading them first saves a build cycle
per quirk. **Caveat: some may be stale or over-broad** — observed once and
generalized, or fixed in a later Qt. Before letting a quirk constrain a design,
consider verifying its exact scope (see `plans/v4-quirks.md` for the audit
method; #11 was rewritten this way on Qt 6.8.2).

1. **Inherited `Q_ENUM`s DO propagate through `newQMetaObject()` (verified
   Qt 6.8.2 — refutes the old blanket rule).** A wrapper that *subclasses*
   the enum-owning Qt class surfaces that class's `Q_ENUM`s unmirrored, at
   least 2 inheritance hops deep (probe: `ProbeDerived.BOne` inherited from
   `ProbeBase`, and `ProbeProcNoMirror.NotRunning/Running/Starting`
   inherited from `QProcess` — all correct). The QML metaobject wrapper
   walks the inheritance chain for enum resolution, even though bare
   `QMetaObject::indexOfEnumerator` does NOT search parents. So: **prefer
   subclassing the Qt class and inheriting its enums; don't mirror
   reflexively.** The mirror is still required when there is NO inheritance
   relationship — `JsIoDevice` (an enum-only stub that does not subclass
   `QIODevice`) and `JsKeys` (mirrors the plain-namespace `tui::Key`/
   `tui::Modifier`, which live on no `QObject`). `JsProcess`'s
   `ProcessState`/`ExitStatus`/`ProcessError`/`ProcessChannelMode` mirrors
   are unnecessary on 6.8.2 (left in place — harmless). **The broader
   cleanup landed (2026-07):** the socket/serial/settings wrappers had their
   hand-written enum mirrors removed and now resolve inheritance-only — the
   only mirrors KEPT are genuinely load-bearing: `BindMode` on the sockets
   and `OpenModeFlag` on `JsSerialPort` (Qt declares these without any
   `Q_ENUM`/`Q_FLAG` at all, so there is nothing to inherit), `SslProtocol`
   on `JsSslSocket` (it's `Q_ENUM_NS` on the `QSsl` namespace, not on the
   class), and `Operation` on `JsNetworkAccessManager` (declared without
   `Q_ENUM`). Regression: `tests/test-v4-quirks.js` (asserts 44 inherited
   names resolve across `QSettings`/`QTcpSocket`/`QUdpSocket`/`QSslSocket`/
   `QSerialPort`).

2. **V4 in Qt 6.8 does NOT accept `async`/`await` syntax.** Use
   `.then()` chains. Promise itself works fine. Rechecked on 6.8.2 (still
   `Uncaught SyntaxError: Expected token ','`); upstream is QTBUG-58620
   ("Add async/await support to V4"), unmoved for 6+ years. Re-check on each
   Qt bump — this gates `.then`-chain ergonomics, so the moment it lands is
   worth a probe.

3. **JS signal handlers receive ALL arguments of a multi-arg Qt signal via
   `.connect(fn)` (verified Qt 6.8.2 — refutes the old blanket rule).**
   Probe: a 3-arg `sig.connect(function(a,b,c){...})` handler saw `[7,8,9]`
   with `arguments.length === 3`. The historical "only the first arg"
   applied to the *deprecated QML implicit parameter injection*
   (`onSignal: doStuff(p1,p2)` with no formal params), not to JS `.connect()`
   callbacks. `signalToPromise` already relies on this — it does
   `resolve(Array.prototype.slice.call(arguments))`, i.e. resolves with the
   FULL arg list for any arity (the `tui-dialog` example unwraps `[0]`
   because its `done` signal happens to be single-arg, not from a hard
   limit). For QML declarative handlers, use explicit formal params
   (`onSignal: (a,b) => ...`); do not rely on deprecated implicit injection.
   Regression: `tests/test-v4-quirks.js`.

4. **`signalToPromise` releases its tracker via `inner.then(release)`,
   not inside the signal handler.** V4 doesn't drain microtasks before
   the next Qt event. Don't undo this in `lib/qore-core/promise.cpp`.

5. **Auto-quit uses a 5 ms `QTimer::singleShot`, not 0 ms (decisively
   reverified 6.8.2).** Flipping the constant to 0 and running a 50-hop pure-
   microtask chain (`p.then(v=>Promise.resolve(v+1))` with no `exit()`,
   auto-quit the only terminator) killed the loop mid-chain — "FINAL" never
   printed in 5/5 trials; with 5 ms it printed `FINAL v=50` every trial. Short
   chains (≤5 hops) drain within the same tick and don't reproduce it; the
   race needs enough microtask hops that the 0-shot timer event interleaves
   before the chain drains. Don't drop the delay. See
   `lib/qore-core/event-tracker.cpp::maybeQuit`.

6. **`exit()` is sticky — first call wins (verified 6.8.2).** `exit(7);
   exit(0)` exits with code 7. See `lib/qore-runtime/exit.cpp`.

7. **`QCoreApplication::exit()` is a no-op if the event loop isn't running
   yet (reconfirmed 6.8.2; still current Qt 6.x).** Code after `exit()` in the
   same evaluate runs (`exit(0); console.log("X")` prints X) because our
   `exit()` defers via `QTimer::singleShot(0, ...)` — the canonical Qt
   workaround (the raw `QCoreApplication::exit()`/`quit()` only signals an
   already-running loop). Note: `QCommandLineParser.process()` needs TERMINAL
   behavior (unwinds evaluate immediately), so it throws a hard-exit sentinel
   instead — see `plans/done/hard-exit.md`; `exit()` itself stays deferred.

8. **`console.log` goes to stderr by default in Qt (verified 6.8.2).** We
   install a message handler in `main.cpp` routing debug/info to stdout,
   warn/error to stderr (probe: `console.log` survives `2>/dev/null`,
   `console.warn` only appears on stderr).

9. **V4 has no `globalThis` (see #32), but JS-side global mutation DOES
   reach the engine global (refutes the old "doesn't mutate" claim —
   verified Qt 6.8.2).** `(function(){return this})()` returns the engine
   global object — the SAME one `engine.globalObject()` writes to (it has
   `exit`/`argv`/`console`/`QFile`). Mutations via `(function(){return
   this})().X=`, implicit `X=`, or top-level `var X` all persist to it
   across `evaluate` boundaries (a later `setTimeout`/REPL line sees them).
   So the original "globalThis.X doesn't mutate" was just #32 in disguise:
   `globalThis` is literally undefined (ReferenceError). From C++ use
   `engine.globalObject().setProperty(...)` for explicit control; from JS
   use `(function(){return this})()` or a plain assignment.

10. **`QStringList` from `Q_INVOKABLE` is NOT `Array.isArray` — but it carries
    the full `Array.prototype` API (verified Qt 6.8.2).** `Array.isArray()`
    returns `false`, yet `.length`, `.forEach`, `.map`, `.filter`, `.join`,
    `.indexOf` all work, and `.map()`/`.filter()` return a real `Array`. So
    you can iterate/transform directly; only reach for
    `Array.prototype.slice.call(list)` (or `Array.from`) when something
    strictly checks `Array.isArray`. (e.g. `QStandardPaths.
    standardLocations(...)` returns one.) Regression: `tests/test-v4-quirks.js`.

11. **Same-name overload resolution is mostly fine on 6.8.2, but verify.**
    Empirically (probe over `Sys`, Qt 6.8.2): different-arity overloads
    dispatch correctly by argument count — `0/1/2/3` args, including
    `0-vs-1` and `1-vs-2`, and same-arity overloads disambiguated by param
    type (`int` vs `QString`) also resolve right. Passing more args than
    any overload picks the longest and warns ("Too many arguments").
    The historical failure ("V4 always calls the shorter one") motivated
    renaming `QDateTime`'s `toString(fmt)` to `format(fmt)` (`js-date-time.h`);
    that simple `toString()`-vs-`toString(QString)` shape does NOT reproduce
    on 6.8.2, so the trigger was narrower (likely the three-way C++ overload
    set with the `Qt::DateFormat` enum variant) or a now-fixed patch-level
    bug. Bottom line: prefer distinct arities/types and add a test exercising
    each overload; only rename (`format(fmt)`) if a test shows misdispatch.
    **Corollary (verified, `JsLocale`, Qt 6.8):** a `qint64`-vs-`double`
    overload pair at arity 1 is NOT disambiguable from JS — V4 has no integer
    type, so every JS number is a double and the `double` overload always wins
    (integer `1234567` → double → `'g'` scientific). Don't expose a qint64
    number overload; route integer-valued doubles to the qint64 formatter
    inside the one double overload (`js-locale.h::formatNumber`). Also: V4
    resolves `Object.prototype.toString` over a same-named Q_INVOKABLE, so
    don't name a wrapper method `toString` — call it `format`/`formatNumber`
    (the `JsDateTime::toString→format` rename above is the same clash).

12. **V4 can't pass wrapper objects as typed C++ reference parameters
    (verified Qt 6.8.2).** A `Q_INVOKABLE QString foo(const JsFoo& x)`
    throws `TypeError: Passing incompatible arguments to C++ functions from
    JavaScript is not allowed.` — V4 routes the conversion through
    `QVariant`, whose metatype for a `QObject`-derived wrapper "does not
    support destruction and copy construction", so the ref conversion
    fails; a `foo(JsFoo*)` overload works. Use `QObject*`, `QString`, or
    primitives for wrapper-typed params; never `const JsFoo&`. Regression:
    `tests/test-v4-quirks.js`.

13. **Q_PROPERTY shadows same-name Q_INVOKABLE methods (verified Qt 6.8.2).**
    A `Q_PROPERTY(QString foo READ foo)` makes `obj.foo` read the *property*
    (a string), and a same-name `Q_INVOKABLE QString foo(int)` becomes
    unreachable — `obj.foo(5)` throws `TypeError: ... is not a function`.
    The property wins; use one or the other, never both for the same name.
    (`JsTimer::interval` is property-only for this reason.) Regression:
    `tests/test-v4-quirks.js`.

14. **`QFile::atEnd()` returns `true` immediately on `/proc` files (verified
    6.8.2, kernel 6.18).** Don't gate reads on `atEnd()`. `readLine()` and
    `readAll()` still work fine on a `/proc` file regardless — drive a
    `readLine()` loop on a string-length check (`String(line).length > 0`),
    not `while (!atEnd())`. (Probe got 56 lines from `/proc/meminfo` this way;
    `readAll()` returns the whole thing as an `ArrayBuffer`.)

15. **`QTimer::start()` with no arguments is a separate overload, and both
    dispatch fine (verified Qt 6.8.2).** This is a specialization of #11
    (0-vs-1-arg overload dispatch works), not a V4 dispatch bug: a live
    `QTimer` fired on both `start(5)` and `start()`. The rule is a
    *declaration reminder* — if you forward `start()` on a wrapper, declare
    BOTH `Q_INVOKABLE start(int)` and `Q_INVOKABLE start()` (see `js-timer.h`);
    inheriting `QTimer`'s `start` unmirrored surfaces both anyway.

16. **V4 only exposes slots and `Q_PROPERTY` on a raw `QObject*` returned
    from `Q_INVOKABLE` — regular public methods are invisible (verified Qt
    6.8.2).** Probe: on a returned `QObject*`, the own `Q_SLOT` `slotM()`
    was callable; the non-invokable `publicMethod()` read `undefined`.
    Create a thin wrapper re-exposing needed public methods as `Q_INVOKABLE`
    (see `JsNetworkReplyWrapper`). Regression: `tests/test-v4-quirks.js`.

17. **Uncaught exceptions inside `.then()` callbacks are silently swallowed
    by V4 (verified Qt 6.8.2).** `Promise.resolve(1).then(function(){ throw new
    Error("boom") })` prints nothing — no stderr, no nonzero exit; the process
    continues as if the callback succeeded. The promise rejects but V4 never
    reports it. Always end `.then()` chains with an explicit `exit(0)` (or a
    terminal `.catch`) so a swallowed throw doesn't masquerade as success.

18. **`QDBusArgument::operator>>(QVariant&)` only works for D-Bus variant
    type ('v').** For plain elements use typed `operator>>`. See
    `convertDbusArgument()` in `js-dbus-interface.cpp`.

19. **Don't subclass `QDBusInterface` — its dynamic meta-object crashes V4.**
    Use composition. See `js-dbus-interface.h`.

20. **Inherited `QObject` slots are NOT surfaced through `newQMetaObject()`,
    but inherited `Q_PROPERTY`s ARE (verified Qt 6.8.2).** Probe on a
    `QObject`-derived instance: inherited `QObject::deleteLater` (a slot)
    read `undefined`, while inherited `QObject::objectName` (a `Q_PROPERTY`)
    read back as a string. Re-expose any inherited slot you need as a
    `Q_INVOKABLE` forwarder; inherited properties come through unaided.
    Regression: `tests/test-v4-quirks.js`.

21. **`Q_ENUM`s on singletons registered via `newQObject()` are NOT
    auto-surfaced (verified Qt 6.8.2).** A `newQObject(instance)` of a class
    with its own `Q_ENUM` exposes `Q_INVOKABLE` methods but NOT the enum
    values (probe: `ProbeSing.hi()` worked, `ProbeSing.POne` was `undefined`).
    Contrast with `newQMetaObject()` (#1), which DOES surface `Q_ENUM`s. Use
    `copyEnumsToJsValue()` from `register-all.cpp` (as `QStandardPaths` does).

22. **Bindings that retain `EventTracker` must store the pointer as
    `thread_local`** (Worker threads run their own engine + tracker). The
    tracker is therefore a **per-thread**, not per-engine, resource: to run
    several `QQmlEngine`s on one thread (e.g. an embedded REPL beside a host
    engine), construct **one** `EventTracker` and pass it to every engine —
    binding two different trackers on a thread silently mis-accounts async ops
    (`registerQtBindings` warns on this). The embedding entry point is
    `installRuntimeOn(engine, tracker, opts)` in `lib/qore-runtime`
    (`makeRuntime` is the single-engine CLI wrapper); see
    `examples/embed/shared-tracker.cpp` and `plans/interactive-hosting.md`.

23. **`QJSEngine::importModule()` is the only way to run ES module code
    (verified 6.8.2).** `engine.evaluate()` rejects `import`/`export` as
    `SyntaxError: Unexpected token 'import'`/`'export'`. Errors come back as a
    value (`ns.isError()`), not thrown; a clean load returns the namespace
    synchronously (probe: `importModule(path).val === 42`).

24. **Worker thread's `QQmlEngine` must be constructed inside the thread's
    started-lambda, not moved via `moveToThread()`.** V4 ties handles to
    the constructing thread.

25. **`Worker::terminate()` must NOT chain `finished -> deleteLater`.**
    Races with dispatch and segfaults. See `JsWorker::terminate()`.

26. **Cross-thread Worker messages are JSON-serialized via the engine's
    `JSON.stringify`/`JSON.parse` (verified, refined 6.8.2).** The old
    "non-serializable payloads raise TypeError" was over-broad — the behavior
    splits by what `JSON.stringify` actually does: **circular structures throw
    `TypeError: Cannot convert circular structure to JSON`** from `postMessage`,
    but **functions / `undefined` / `Symbol` values are silently DROPPED**
    (stringify skips them, so `postMessage({fn: function(){}})` arrives as
    `{}` — no error). Only JSON types survive (no `Date`/`Map`/`Set`/`QObject`
    — they stringify to `{}` or arrays). Verify round-trips; don't assume a
    missing field is a worker bug.

27. **TuiItem's default property is `data`, not `children`.** It routes
    `TuiItem*` to `children` (visual tree) and other `QObject*` to
    `resources`. This allows non-visual QtQml elements (`Timer`,
    `Binding`, `Connections`) and registered Qt bindings (`Process`,
    `TcpSocket`, etc.) to be placed directly inside `Screen { ... }`.

28. **`eng->throwError()` during `componentComplete()` leaves a pending
    JS exception that blocks V4 timer/signal dispatch.** Use `qWarning()`
    for non-fatal Screen init failures (non-TTY stdout, etc.) instead of
    `throwError()`. Only `throwError()` for genuine programmer errors
    (double Screen, wrong thread). (Scope note, 6.8.2: this is the C++
    `eng->throwError()`-during-`componentComplete` path specifically — a JS
    `throw` inside `Component.onCompleted` is the OTHER path and does NOT
    block dispatch: the engine reports it and a later `Timer` still fires.
    The C++ blocking path is already mitigated in `tui-screen-base.cpp` via
    `qWarning`; not re-probed — re-introducing the `throwError` is invasive.)

29. **Multiple `Binding {}` elements on the same property is unsupported
    by the QML engine** (not V4-specific — `qmllint` flags it as
    "duplicate bindings"; runtime also rejects the analogous duplicate
    property declaration with "Duplicate property name", verified 6.8.2).
    Use property expressions for multi-state. Single-condition `Binding`
    works correctly.

30. **Property bindings fire during QML component creation, before
    `componentComplete()`.** `TuiScreen::scheduleRender()` guards with
    `m_renderPending` in the `singleShot` callback so a direct
    `doRender()` in `componentComplete()` cancels the spurious
    scheduled render. Without the guard, the scheduled render overwrites
    `m_lastOutput` with a no-op diff frame.

31. **A Worker with an `onmessage` handler must NOT use the idle auto-quit.**
    The worker's `EventTracker` idle-quit (`topLevelFinished()` → 5 ms
    `loop.quit()`, quirk #5) fires once the worker's top level finishes and
    its async refcount is 0 — but a message handler holds no refcount, so the
    loop self-destructs ~5 ms after start. When idle this is invisible (all
    round-trips finish first); **under CPU load the loop quits mid-conversation
    and later cross-thread `deliver` events hit a dead loop**, stalling the main
    script forever (it never reaches `exit(0)`). Surfaced as a flaky
    `test-sql-worker.js` hang (~45% under parallel load; pipe-vs-file stdout was
    a red herring — both hang). Fix: a worker that registered `onmessage`
    `tracker.retain()`s (long-lived actor, Web Worker semantics —
    `worker-idle.js`: "sits until terminated"); `terminate()` ends the loop
    directly via `m_loop->quit()`. Fire-and-forget workers (no handler) still
    auto-quit when their work drains. See `lib/qore-runtime/worker.cpp`.

32. **V4 (Qt 6.8) has no `globalThis` (reconfirmed 6.8.2).** `typeof
    globalThis` is `undefined`; referencing it throws `ReferenceError`. Reach
    the engine global object from JS via `(function(){return this})()` — the
    SAME object `engine.globalObject()` writes to (verified: it carries
    `exit`/`argv`/`console`/`QFile`). See #9 for why this matters.
    Used by `test-binding-load.js` to assert
    the `require('qore:<name>')` loader installs no globals.

33. **V4 only registers a *firing* Promise reaction when `.then` is called from
    inside a JS script (`engine.evaluate`).** A post-evaluate C++ call
    `r.property("then").call({...})` on a held `QJSValue` promise registers
    nothing that ever fires — the resolve/reject handler is silently dropped,
    even for an already-resolved promise, and even if you retain the promise +
    handler `QJSValue`s so GC isn't the cause. Promise microtask drain is tied
    to `evaluate` boundaries (cf. #4), so `.then` must execute within one. To
    attach a handler from C++, route the promise through a temp global and
    `.then` it inside a fresh `evaluate` (mirrors the user's own inline
    `.then(...)`, which works for both immediate and delayed settlement). See
    `Repl::evaluate` in `lib/qore-runtime/repl.cpp`.

34. **V4 attached-type wrappers forward only property reads, not methods.**
    Accessing an attached type by name in JS (`Foo.bar` where `Foo` is a
    `QML_ATTACHED` type) resolves `bar` only if it's a value/`QObject*`-typed
    `Q_PROPERTY` on the attached object — methods, slots, and function-valued
    (`QJSValue`) properties all read back `undefined`. So `LOG.module` (a
    property) works but `LOG.INF(...)` (a method/slot) cannot; reach the same
    object through a `QObject*`-valued property (`LOG.self.INF(...)`) and the
    slot is callable. The forwarding lives in `QQmlTypeWrapper::virtualGet`, so
    declarative vs imperative registration does not change it (verified Qt
    6.8.2). Killed the attached-`LOG.INF` sugar in `plans/qml-logging.md` §3.2.
35. **QML `console.*` fills `QMessageLogContext` independent of
    `QT_MESSAGELOGCONTEXT` — C++ `qC*` does not.** A `qInstallMessageHandler`
    callback receives `file`/`line`/`function` for every QML `console.log`/
    `info`/`warn`/`error` call — `file` is the emitting `.qml` source URL,
    `function` is `"expression for <handler>"` — and this survives a
    Release/RelWithDebInfo build with **no** `QT_MESSAGELOGCONTEXT` define.
    C++ `qCInfo(cat) << …` is the opposite: its context is macro-captured
    (`__FILE__`/`__LINE__`/`Q_FUNC_INFO`) and strips to `<null>`/`0` in
    non-debug builds unless `QT_MESSAGELOGCONTEXT` is defined. The QML engine
    sets the context from its own V4 frame tracking, bypassing the macro path.
    `context.category` is `"qml"` for bare console calls, or the
    `LoggingCategory` name when passed as the first arg (`console.info(cat,…)`).
    Load-bearing for `plans/qml-logging.md`: file→category inference works under
    stock qorejs/qoreml with no rebuild. Verified Qt 6.8.x (local probe);
    regression: `tests/test-log-inference.qml`. (Note: qorejs's own
    `scriptMessageHandler` in `main.cpp` ignores the context and prints `msg`
    only — #35 matters for the `Log` plugin's handler, which DOES use
    `context.file` for inference.)
    **Corollary (cost real time, 2026-07-28):** because the category follows the
    EMITTING frame's file, a helper that logs a probe record on a caller's behalf
    discovers ITS OWN category, not the caller's. Moving
    `discoverOwnCategory()` into a shared module (`app/qorejs/remote-shared.js`)
    therefore muted the wrong category and put the remote hosts' own narration
    back on the wire. Pass a probe CLOSURE defined in the calling file
    (`shared.discoverOwnCategory(function () { print(""); })`) — the closure's
    frame is what inference reads. Regression: `tests/tui/test-rung5-log.sh`.

36. **`QLoggingCategory(const char*)` does NOT copy the name — it stores the
    pointer verbatim.** Qt's design assumes the `Q_LOGGING_CATEGORY` macro's
    string-literal storage (static duration). Constructing a runtime category
    from a temporary (`new QLoggingCategory(name.toUtf8().constData())`) leaves
    a **dangling name pointer**: `categoryName()` and the handler's
    `context.category` read freed memory. A 1-char name (`"n"`) survives by
    luck (the freed byte isn't reused yet); a 3-char one (`"net"`) corrupts.
    Own the UTF-8 for process lifetime and pass a stable pointer —
    `LogCore::acquireCategory` keeps a `QList<QByteArray>` of names and passes
    `last().constData()` (the implicitly-shared buffer is stable even as the
    list reallocates and moves the QByteArray handles). Cost real time to find
    (the "n" test hid it); verify any future runtime `QLoggingCategory` the
    same way. Verified Qt 6.8.x.

37. **V4 (Qt 6.8.2) rejects object spread (`{...t, x: 1}`) —
    `SyntaxError: Unexpected token '...'` — while ARRAY spread
    (`[...a, x]`) works.** Also verified working: arrows, template
    literals, optional chaining `?.`, nullish coalescing `??`,
    `Object.assign`. Write immutable-update code as
    `Object.assign({}, t, {x: 1})`. Sibling of quirk #2 (no
    `async`/`await`); re-probe on Qt bumps. Bites the React-style
    state idiom in `plans/wui.md` §6.4.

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

- **`Qore.Bluetooth` — BLE central (2026-09-07)**, `plans/` n/a (planned inline).
  The second rung of making qorejs the dendrite tooling runtime: ~6 python
  tools + the HIL suite lean on bleak, and Qt 6.8's Bluetooth module rides the
  SAME BlueZ D-Bus backend for central when BlueZ >= 5.42 — so the plugin is a
  faithful bleak replacement, not a reimplementation. v1 scope is **central
  only**: discovery/observer (manufacturer data, RSSI), connect, service +
  detail discovery, characteristic read/write (three write modes), descriptor
  read/write with the RAW Qt CCCD recipe for notifications (no sugar —
  `writeDescriptor(c.cccd(), "\x01\x00")`). Deliberately OUT: the peripheral
  role, and pairing — Qt 6 removed its pairing-agent API entirely, which is why
  the D-Bus export seam above exists; a BlueZ `Agent1` fixed-passkey agent over
  `DBusConnection` is the deferred follow-up (it replaces dendrite's
  `ble_agent.py`, shared by flash/HIL/ble_console).
  **Subclass vs composition splits the class set.**
  `JsBluetoothDiscoveryAgent` SUBCLASSES `QBluetoothDeviceDiscoveryAgent`, so
  its `Q_ENUM`s and `finished`/`canceled`/`errorOccurred` come free (quirk #1);
  every GATT class is COMPOSITION (`QLowEnergyController`'s ctors are private —
  `createCentral` is the only door), so their enums are mirrored with
  `= Qt::X` initializers (SslProtocol pattern) and every signal is relayed as
  an own clean-typed one. Three findings worth keeping. (a) **A value-type
  signal argument cannot cross to JS** — `QBluetoothDeviceInfo`,
  `QLowEnergyCharacteristic`, `QLowEnergyDescriptor` are all value types, so
  each such signal is intercepted and re-emitted with a QObject HANDLE:
  `deviceDiscovered` → `deviceFound(device)`, `characteristicChanged(char,
  ArrayBuffer)`. That is the plugin's one naming deviation from Qt, and it is
  forced, not stylistic. (b) **A value-type member goes stale**: a handle
  created at discovery holds a COPY, so the service re-looks-up
  `m_svc->characteristic(uuid)` and `refresh()`es the handle before every
  re-emission; handles are cached by uuid so a signal's handle is `===` the
  `characteristics()` handle (the identity a JS `if (c !== mine) return` guard
  needs). (c) **`manufacturerData()` returns hex strings, not ArrayBuffers** —
  the binary-data rule covers direct QByteArray returns/signal args, but a
  QByteArray nested inside a `QVariantMap` does not reliably convert at the V4
  boundary. Tracker+GcPin edges: agent while scanning, controller while
  `state != Unconnected` (driven off the state EDGE — Qt ignores a
  `connectToDevice()` while already connecting), service while
  `RemoteServiceDiscovering`. `mtu()` is always -1 on Linux (BlueZ D-Bus does
  not expose the negotiated ATT MTU) — documented, not engineered around.
  Two smaller facts the build turned up. Debian ships the module in
  **`qt6-connectivity-dev`** (Bluetooth+NFC together), not a `qt6-bluetooth-dev`;
  and `QLowEnergyDescriptor` has **no `isReadable()`/`isWritable()`** on 6.8
  (only `isValid`/`type`/`value`), unlike the characteristic. Also confirmed at
  runtime: enum values land FLAT on the metaobject wrapper
  (`QLowEnergyService.WriteWithoutResponse`, not `.WriteMode.…`), the agent's
  `Q_FLAG(DiscoveryMethods)` registers the underlying enum too (so
  `agent.LowEnergyMethod` resolves through inheritance), and every pinned value
  matched the docs.
  Tests: `tests/test-bluetooth.js` (`// requires: bluetooth`) is two tiers —
  hardware-free (namespace shape, enum pins incl. the non-obvious
  `Error.UnknownError === 100` and `ServiceError.CharacteristicReadError === 5`,
  `Bluetooth.central(null)` TypeError, pure agent surface) always runs; the
  live tier is env-gated (`QOREJS_BT_SCAN=1` asserts `finished`, never a device
  COUNT — a quiet room must not flake; `QOREJS_BT_ADDR=<addr>` walks GATT
  end-to-end). `tests/helpers/bt-peripheral.py` is a best-effort PyQt6
  peripheral peer (BlueZ may refuse advertising without experimental flags).
  Examples: `examples/bluetooth-scan.js`, `examples/bluetooth-gatt.js`.
  **Coverage status: the scan tier is validated live** (real adapter, 15+
  devices, names/RSSI/manufacturer-data decoded through the handle path — which
  is the value-type mechanism, the main design risk). **The GATT tier is NOT
  yet exercised against hardware**: no reachable peripheral accepted a
  connection during the build session — `bluetoothctl connect` failed on the
  same boards, so it is environmental, not the plugin — and a same-adapter
  local peripheral cannot serve as a loopback peer (BlueZ will not connect an
  adapter to itself), which is the real limit of `bt-peripheral.py`. Validate
  read/write/notify against a live board before trusting that half.
  Buildroot: `BR2_PACKAGE_QOREJS_BLUETOOTH` default n (selects
  `qt6connectivity`; the image also needs bluez_utils for a live adapter).
  Deferred beyond pairing: peripheral role, and a `ble-console` (Nordic UART
  char-at-a-time shell) — that one needs a raw-stdin story JS does not have
  (`LocalTerminal` is QML/Tui-only, no `QSocketNotifier` binding).

- **D-Bus service-side export LANDED (2026-09-06)** — the `Qore.DBus` plugin's
  second half: exporting JS-callable methods ON the bus, not just calling them.
  One generic surface over Qt's public `QDBusVirtualObject` (no private
  `QMetaObjectBuilder`): `new DBusConnection('session'|'system')` wraps the
  SHARED `sessionBus()/systemBus()` handle, `exportObject(path, {interface,
  methods})` registers a virtual object whose `handleMessage` decodes each
  call's args per the declared `in` signature (shared `DbusMarshal` — the
  decode chain extracted from `js-dbus-interface.cpp`), dispatches to the JS
  `call`, and marshals the reply per `out`. Declarative QML face is sugar over
  the same engine: `DBusConnection { DBusObject { DBusMethod {...} } }`
  registers each object at its own `componentComplete` (children first — and
  a registration failure there is a `qWarning`, never a `throwError`, quirk
  #28). Error contract: a JS `throw` replies `io.qorejs.Error.JsError`; a
  `{__dbusError, message}` return replies the named error. Tracker+GcPin live
  on the connection while ≥1 object is exported (HttpServer shape — answers
  keep the loop alive; the handle itself is Cpp-parented, no pin needed).
  Four findings worth keeping. (a) **`registerVirtualObject` does NOT answer
  `org.freedesktop.DBus.Introspectable.Introspect` for you** — the call is
  dispatched into `handleMessage` like any method; the object must reply with
  its own `<node>`-wrapped XML (python-dbus proxies limp through without it,
  but every well-behaved client introspects). (b) **A `QQmlListProperty`
  append callback runs MID-CREATION** — never `setParent()` there
  (`setParent_helper` segfaults inside `QQmlObjectCreator`); store the
  pointer, QML sets the parent link before any `componentComplete` fires.
  (c) **`QQmlListProperty(ctor)`'s `data` argument is what the callbacks
  receive** — passing `&m_list` while casting `list->data` to the owner type
  reads garbage members (`std::bad_alloc` on first append); pass `this` for
  both. (d) **v1 signatures are scalar-only** (`b y n q i u x t d s o g v`);
  containers and `h` are rejected at export time — extend `DbusMarshal` when
  something needs them. Integers are never rounded (JS `1.5` for `u` is an
  `InvalidArgs` reply); `x`/`t` above 2^53 are documented-lossy. Tests:
  `tests/test-dbus-export.js` + `tests/helpers/dbus-client.py` (the INVERSE
  of the roundtrip pattern: qorejs is the service, an out-of-process python
  client asserts typed replies incl. `dbus.UInt32`-ness and both error-reply
  names) + `tests/fixtures/dbus-export.qml` (both faces, one helper).
  First consumer deferred to the Bluetooth work: a BlueZ `Agent1`
  fixed-passkey pairing agent (replacing a dendrite python tool) — Qt 6
  removed its pairing-agent API, which is why raw D-Bus export exists at all;
  the future `Qore.Bluetooth` plugin (Qt6::Bluetooth, same BlueZ D-Bus
  backend bleak uses) depends on this seam.

- **RTT terminal** — `plans/done/rtt-terminal.md`: **DONE (2026-08-03), all five
  rungs, validated on an nRF52840 over SWD.** The `Qore.JLink` plugin
  (`lib/qt-bindings/jlink/`) plus `examples/rtt-tui.{js,qml}` — a device's log
  stream and its interactive shell in two panes of one terminal, replacing
  `openocd rtt server` ×2 + tmux + two `nc`. First non-Qt external library in the
  tree, and the first thing that polls a device.
  **One JS type, two transports** (`RttSession`, `require('qore:jlink')` /
  `import Qore.JLink`): the transport is named only in `open()`'s option map, and
  the split lives behind an internal `RttBackend` — *not* an `if` in the session,
  because RTT has no readiness signal (`RTTERMINAL_Read` returns
  bytes-available-now) so `JLinkBackend` must poll while `TcpBackend` must not
  (`readyRead` is free). `JLinkBackend` is the only class in the tree owning a
  poll `QTimer`; it backs off 10→100 ms over a run of empty reads and snaps back
  on traffic or a write. **Per-channel objects** (`session.channel(up, down=-1)`,
  idempotent on `up`) rather than a channel argument, so panes bind directly and
  never filter; channels outlive open/close, so a UI keeps its bindings and
  scrollback across a reconnect. UTF-8 reassembly lives in the CHANNEL (`m_pending`),
  not the backend, so the two transports share zero decoding code:
  `dataReceived` is raw-as-read, `textReceived` is complete sequences only.
  **`libjlinkarm.so` is dlopen'd, never linked** — proprietary, user-installed,
  versioned path — so the plugin builds and its TCP transport works fully on a
  machine that has never seen SEGGER software, and `QOREJS_BUILD_JLINK` can
  default ON (Buildroot defaults it OFF: host-side debug tool, not target
  runtime). `open()` NEVER throws on a missing library; it returns false with an
  `errorString`, and the TUI starts anyway to say so.
  Five findings worth keeping. (a) **`RTTERMINAL_Control/Read/Write` exist ONLY
  under the `JLINK_` prefix** (V9.24.1) while every other entry point carries both
  `JLINK_` and `JLINKARM_` — so the resolver tries both prefixes PER SYMBOL; a
  single global prefix choice resolves one group and not the other. (b) **An
  explicitly named library path is authoritative** — if it fails to load the
  search stops rather than falling through to `/opt/SEGGER`, which is both the
  honest behaviour and the only way a machine that HAS the library can test the
  absent path. (c) **Zephyr's RTT output is ANSI-coloured** on both channels
  (`CONFIG_LOG_BACKEND_SHOW_COLOR`, shell cursor moves) — which the rework below
  now RENDERS rather than strips.
  (d) **The device echoes what you send it**, so the prompt must NOT echo locally
  or every command appears twice. (e) A `Screen` has no `log()` — that is
  `InlineRegion`'s, and it is why the rework's split layout is an InlineRegion.
  The probe is an **exclusive claim** (openocd and the native backend cannot both
  hold it) and libjlinkarm keeps one global connection with no handle, so a second
  concurrent native `open()` is refused process-wide. Over TCP the down channel
  must equal the up channel (an openocd `rtt server` writes to its own index).
  Deliberately omitted: `channels()`/`GetDesc` and a caller-supplied
  `rttControlBlock` — both need SEGGER struct layouts this plugin refuses to
  guess; `Control(Start, nullptr)` auto-searches instead, leaving the native
  backend with zero struct exposure. Tests: `tests/test-jlink.js` (absent-library
  path, enum passthrough), `test-rtt-tcp.js` (routing, byte-exact `writeLine`,
  mid-UTF-8 split with a two-delivery guard, single-`error` fatal path),
  `test-rtt-gcpin.js`, `test-rtt-lifetime.sh` (tracker retain/release — a shell
  test with an out-of-process fake server, because every in-process timer AND a
  listening `QTcpServer` retain the tracker themselves and would mask it),
  `tests/tui/test-rtt-tui.sh` (headless end-to-end).
  **UI rework LANDED (2026-08-04) — real terminal emulation, not fullscreen.**
  The original two-pane fullscreen `Screen` (both panes ANSI-STRIPPED into
  `Label`s, host-side `Input` line editor) is replaced: `examples/rtt-tui.qml` is
  now an **`InlineRegion`** (no alt-screen) whose bottom ~1/3 is the shell and
  whose LOG stream is written raw — **escapes intact** — into the REAL terminal
  scrollback above it via `root.log()`, so the HOST terminal renders the colours
  and the user's own Shift-PgUp is the log history. The shell pane is always the
  emulator; **`--mode` picks only where the LOG goes** — `split` (real scrollback:
  unlimited history, prompt never shoved), `mix` (interleaved into the emulator,
  Zephyr `CONFIG_SHELL_LOG_BACKEND` console style: chronological against your
  commands but capped at the pane's ring and gone at quit), or `both`. The two
  scrollbacks are genuinely different resources — the terminal's is unlimited,
  searchable and survives the process; the widget's is a capped ring paged by the
  mouse wheel — and a single interleaved stream cannot live in the real one,
  since anything sharing a surface with a redrawing prompt must be repainted with
  it. `--shell-rows` overrides the auto third; `--scrollback` sizes the ring.
  The reusable piece is a new **`Terminal` widget** (`import Tui`,
  `lib/tui/widgets/tui-terminal-view.*`) over a new **`VtParser`**
  (`lib/tui/vt/vt-parser.*`) — the first bytes→cells direction in the tree
  (`ansi-emitter` is cells→bytes; `KeyParser` is host-bytes→KeyEvent). Parser
  scope: C0, CSI cursor/erase/scroll/insert-delete, SGR 16/256/truecolor,
  DECSTBM, DECSC/DECRC, deferred-wrap autowrap, `?25`/`?7`/`?1049` alt-screen;
  OSC/DCS parsed-and-DISCARDED so a title string never corrupts the grid. LF is
  cooked (CR+LF), deliberately — a device stream's bare `\n` must not staircase.
  Four findings worth keeping. (a) **Raw key passthrough has to re-encode.** The
  Screen owns the tty in raw mode and decodes bytes to `KeyEvent` before dispatch,
  so there is no raw-byte path to a focused item; the widget therefore carries
  `keyToBytes()`, the exact inverse of `KeyParser` (printables from
  `KeyEvent::text`, `Ctrl-X` = the key code itself, xterm `\x1b[1;<mod><final>`
  for modified arrows/Home/End). Adding a second dispatch path would have
  duplicated Tab/popup/focus-nav handling for one widget. (b) **Ctrl-C needed the
  one framework change**: `TuiTerminal::drainKeys` swallowed `0x03` before it
  could ever become a `KeyEvent`, so a device shell could never receive it — new
  `interceptCtrlC` property (`TuiTerminal` + forwarding `TuiScreenBase`
  `Q_PROPERTY`), **default `true`** so every existing Screen is untouched; the RTT
  example opts out and quits on Ctrl-D. (c) **A `QByteArray` signal argument
  crosses to JS as an ArrayBuffer** (see the binary-data rule above) — whose
  `.byteLength` is the byte count and whose V4-overridden `toString()` returns
  the UTF-8 decode, so `d.byteLength` AND `String(d)`/`QFile.write(d)` all work on
  the SAME value. `JsRttChannel::write` checks `isString()` first because a JS
  CALLER may pass either a string or an ArrayBuffer (input dispatch), NOT
  because the read side delivers strings; the example feeds the emulator from
  `textReceived` (the channel's UTF-8 reassembly) so a mid-sequence chunk cut
  doesn't render half a glyph. (d) **An InlineRegion's root child does not fill the region** —
  it collapses to content height, so the shell rendered `80x0` until the root
  `Vbox` got `Tui.fillHeight` (`cli-tui.qml`, the only prior InlineRegion host,
  uses `regionHeight: 1` and so never hit it). Tests:
  `tests/tui/test-tui-terminal.sh` + `terminal-vt-check.js` (SGR 16/256/truecolor,
  attrs, CR, autowrap, scrollback, LF-newline, and the key-passthrough path
  incl. forwarded Ctrl-C — the SU case asserts row CONTENT via `rowText`, since a
  scrollUp that pushes the top row n times has the right row COUNT and only
  differs in what paging back shows); `test-rtt-tui.sh` now runs ALL THREE modes
  and asserts the shell pane renders ANSI into cell colours (the inversion of the
  old strip assertion), the per-mode log routing in BOTH directions (split must
  not leak the record into the pane; mix/both must show it there), and that a
  typed line arrives as `<line>\r`. Validated live on the nRF52840 (Zephyr 4.4.1,
  native SWD): coloured prompt + `help` table render, no `?1049h` (genuinely
  inline), Ctrl-C reaches the shell, Ctrl-D quits.
  **The `rtt` CLI LANDED (2026-08-04, `plans/rtt-cli.md`, all three rungs):**
  `examples/rtt-cli.js` over `lib/cli.js` — `probe` (library, then open, then a
  greppable key/value report; exit 0 only when connected), `tap` (RAW capture
  straight off `dataReceived` — no VT parser, no UTF-8 reassembly, no stripping,
  no line buffering, the one command that separates "the device truncated it"
  from "the display ate it"), `exec` (one shell command, echo dropped and ANSI
  stripped, finish on an idle gap), `tui` (the two-pane terminal — `rtt-tui.js`
  is DELETED, its check re-pointed at the verb), plus `open`/`close`; bare argv
  gives the `cli.runTui` modal shell. **argv is dispatched as ONE `cli.js` line**
  (`--help` rewritten to `?`, any other `--flag` refused with a pointer), so the
  grammar is character-identical in a shell script and at the prompt — and that
  is why options are `field=value`, not `--flag`. `/session` (config the user
  typed, `$QOREJS_RTT_*` defaults, `export`/`import` = the saved profile) is
  deliberately a different node from `/status` (`cli.qobject` over the live
  `RttSession` — different lifetimes, and merging them would make `set
  connected=true` look meaningful). Async verbs need nothing from `lib/cli.js`:
  a verb returns a status envelope at once and works from signal handlers
  through a HOST object (`out`/`err`/`hold`/`finish`) — stdout+`exit` one-shot,
  `InlineRegion.log()` no-op-finish in the modal shell. Four findings worth
  keeping. (a) **`require()` did not strip a shebang** while the script runner
  did, so an executable tool was un-`require`-able (`SyntaxError` from inside the
  CommonJS wrapper) — fixed in `lib/qore-runtime/require.cpp`, which is what lets
  the tests drive the verbs in-process. (b) **`probe` must open BEFORE reporting
  the library rows**: libjlinkarm.so loads once per PROCESS and first load wins,
  so `jlinkAvailable()` would pin the default search hit before a configured
  `library-path` was seen; the pin being authoritative is also what makes the
  absent-library case testable on a machine that HAS one (the open never reaches
  hardware). (c) **`exec`'s command is `cmd=` plus every remaining BARE word,
  joined** — the tokenizer has no quoting, so `exec cmd=kernel version` arrives
  split. (d) `cli.js` gained `cli.container({children, verbs})` (a verb-bearing
  root that keeps sub-nodes — a plain object still means a bare container),
  per-verb `help` text, and a public **`dispatchOk`** (a one-shot exit code must
  come from the envelope's `ok`, never from sniffing rendered text for
  `failure`). `/channel` was not built (two channels are still all that is in
  play). **`tui` from INSIDE the modal shell LANDED (2026-08-05)** — it used to
  be refused (`cli.runTui` holds the controlling terminal and `rtt-tui.qml` is a
  second `InlineRegion`); the fix is `plans/tui-from-repl.md`'s mechanism minus
  the C++, generalized into `lib/cli.js`: **`core.openModal(url, props) ->
  Promise` + `setModalHandler(fn)`**, implemented by `lib/cli-tui.qml` (park the
  request on a zero-interval `Timer` — a verb runs synchronously INSIDE
  `dispatch`, so the tree may only be touched once that unwound — then
  `fullscreen`, swap the prompt, settle from `done`). The open/close mechanics
  live in **`lib/modal-host.js`**, the ONE copy shared by `cli-tui.qml` and
  `repl-tui.qml`'s `tui.open()` (qrc-embedded beside the REPL document) — before
  the extraction the two ~90-line blocks had drifted: only the CLI copy applied
  the modal's `interceptCtrlC` and forwarded `hostKeyPressed`. A host that
  registers no handler rejects, so a verb has one code path. Two consequences:
  the modal document CANNOT be `rtt-tui.qml` (that IS the second region), so the
  pane was split out as **`examples/RttShell.qml`** (plain `Vbox`, `signal done`,
  a `logSink` for the log stream; CapitalCase because QML resolves it as a TYPE)
  with `rtt-tui.qml` reduced to the standalone `InlineRegion` host passing itself
  as the sink; and **`mode=split` AND `mode=both` cannot survive the swap**
  (fullscreen has no scrollback above it — `log()` buffers to a capped ring), so
  both degrade to `mix` with the reason in the verb's output (`both`'s scrollback
  half would otherwise drop quietly while the status bar still said "both"). The
  modal contract gained two OPTIONAL members the front-end honours: `property
  bool interceptCtrlC` (applied to the region while up, restored after — Ctrl-C
  must reach the DEVICE shell) and `function hostKeyPressed(key, text)` (the
  region owns the tty and decodes bytes to key events, so a modal wanting Ctrl-D
  gets it forwarded after item dispatch); Ctrl-C otherwise cancels the modal —
  or, in the one-loop-turn window before the parked request opens, cancels the
  REQUEST — never the session (a Ctrl-C batched with the `tui` line via
  paste/macro lands exactly there). Two rules learned the hard way: a modal that
  `.connect`s senders OUTLIVING it (the RTT session and its channels) must
  **disconnect in `Component.onDestruction`** — Qt does not drop a `.connect(fn)`
  closure when the capturing document dies, so every device line after Ctrl-D
  dispatched a dead closure (TypeError per line, stacking per open; same shape
  as the GcPin wedge class); and a notice routed through `logSink` needs a pane
  fallback (`emitLog` writes the pane when the sink is null — a link-lost
  message must not vanish with the sink). Tests:
  `tests/test-rtt-cli.js` (tree/help/completion, the profile round-trip, the
  pinned-absent-library probe, TCP probe + `exec` against a fake openocd, the
  modal `tui` request against a fake front-end handler, argv rewriting),
  `tests/tui/test-rtt-cli-modal.sh` + `rtt-modal-check.js` (headless
  `QOREJS_TTY=buffer`: typed line, fullscreen swap, the pane renders the device's
  ANSI, keys reach the device, Ctrl-D restores a working prompt, post-close
  device traffic dispatches nothing (stale handlers would TypeError — the
  wrapper greps the process output), a Ctrl-C batched with the `tui` line
  cancels the pending request without killing the session),
  `tests/test-rtt-cli-tap.sh` +
  `rtt-fake-feed.js` (byte-exact file compare against an out-of-process feeder —
  ANSI run plus a UTF-8 sequence cut across two writes; out-of-process because
  that IS the claim), extended `tests/test-cli.js`. The fake-`rtt server`
  scaffolding itself (server pair, canned Zephyr ANSI, `say`/throwing `fail` —
  the quirk-#7 false-green guard) lives once in `tests/tui/rtt-fake.js`.
  Open question from the terminal work, device-side not ours: this firmware's
  `ft_pb_dump` records arrive with the LAST CHARACTER of individual fragments
  missing (`FromRadi`, `(57 bytes`, empty `portnum:`/`hop_limit:` values) while
  LATER lines of the same record survive — verified in a RAW `dataReceived`
  capture with no parser in the path, so it is not the emulator. The scattered,
  non-tail loss is the signature of a Zephyr RTT up-buffer overflow under
  `MODE_NO_BLOCK_SKIP` (many small writes per dump); suspects are
  `CONFIG_LOG_BACKEND_RTT_BUFFER_SIZE` (1024 is small for hexdump bursts),
  `_MODE_DROP` vs `_BLOCK`, and whether the dump uses `LOG_HEXDUMP` or many
  `printk`s. Unconfirmed — the device stopped emitting on channel 1 after the
  probe attach/reset (shell stayed responsive), so re-capture before concluding.

- **Remote QML/TUI** — `plans/tui-remote.md`: "the import is the seam" —
  one QML document runs local, `--serve` (state only), or `--remote-ui`
  (renders against a remote device). The rung-5
  core design is **decided** (2026-07-16, two probes on 6.8.x): client proxies
  are **synthesized QML** codegen'd from `InterfaceDesc` (no private
  `QMetaObjectBuilder`; QML `function`s DO land in the runtime metaobject,
  `QVariant`-typed), relay singleton via `qmlRegisterSingletonInstance`;
  transport is **JSON frames over one `Qore.HttpServer` WebSocket** (framing/
  TLS/auth free, shared with wui's sync channel; protobuf deferred to MCU);
  MVP slice = `--serve`+`--remote-ui`, fixed `Device` module, single client,
  full dump, freeze-on-disconnect + `Device.Remote.connected`,
  promise-returning methods, `InterfaceDesc`-hash version guard.
  **Rung-5 POC LANDED (`examples/device/`):** proved
  the whole state seam first with a hand-written `Device` QML module
  (since replaced by codegen, see below) resolved via `$QML_IMPORT_PATH`, a headless
  device host (now `--serve-state`) exposing a real `device.qml`'s metaobject state over
  `HttpServer.ws('/device')`, and a
  transport-unaware `app.qml` (`import Tui; import Device`). All four mechanics
  green: property streaming (device NOTIFY → proxy binding), method call →
  `.then()` Promise (correlated `MethodReturn`, resolve fires from the
  `ws.message` handler so microtasks drain, quirks #4/#33), signal → `onXyz`,
  two-way write with single-client provenance suppression (device skips echoing
  the client's own write, wui §9.1a mech 1). Single-client refusal works.
  Covered by `tests/tui/test-rung5-poc.sh` (headless `rung5-check.qml` mechanics +
  buffer-TTY `fixtures/rung5-tui.qml` render).
  **`InterfaceDesc` introspection LANDED (slice 1 step 1):** `repl.interfaceOf(obj,
  includeInherited?)` serializes a whole QMetaObject to the §7 descriptor —
  `{typeName, properties:[{name,type,writable,constant,notify?,enumType?,values?,
  numbers?}], signals, methods, enums}`, arrays in declaration order (deterministic
  `JSON.stringify`, hashable for the version guard). Distinct from `schemaOf`,
  which stays on the cli field-type vocabulary: `interfaceOf` reports RAW
  metaobject type names (`QString`/`double`/`QVariant`), since mapping to a QML
  keyword is the client codegen's job. `signals` EXCLUDES property NOTIFY signals
  (implied by `properties[].notify`; emitting both would make codegen declare a
  signal beside the property that generates it), and the walk is **declared-only**
  by default (`propertyOffset`/`methodOffset`/`enumeratorOffset`) so QObject noise
  never reaches the wire — `includeInherited` opts into the full walk a C++
  wrapper needs. The device host derives its streamed-property set (by
  declared type, `QVariant` falling back to a live-value check), its signal list,
  and a **method allow-list** from it, sends `{t:"iface"}` as the first frame, and
  warns on a non-CONSTANT NOTIFY-less property. Tests:
  `tests/test-repl-interface.js`.
  **Proxy codegen + version guard LANDED (slice 1 step 2):** the client now
  SYNTHESIZES the proxy module from the `iface` frame — `lib/device-proxy.js`
  (`generateType`/`generateQmldir`/`writeModule`: metaobject type → QML keyword,
  `a0`/`a1` for moc-stripped param names, `set<Name>()` per writable property —
  a function, not a binding, or a streamed update loops back into a write; a
  device-side `readonly` property is still a writable proxy property, since the
  relay assigns it externally). **A QML object has ONE name space and a keyword
  set the device does not share**, so codegen claims names in precedence order
  (properties → signals → methods → generated setters) and DROPS whatever loses,
  recording it as a `// dropped:` line in the generated source; parameter names
  are uniquified for the same reason (a synthesized `a1` can collide with a real
  one). Dropping degrades one member; emitting a duplicate or a keyword
  (`property bool function`) fails to compile the module, and no module means no
  types and therefore no UI at all. Plus the hand-written relay `lib/device-remote.qml`
  (transport, not interface — copied verbatim into every generated module).
  the client host (now `qorejs --remote-state <host:port> <app.qml>`) does:
  connect → codegen into a `QTemporaryDir` → `addImportPath` → hand the LIVE
  socket to the relay (`Remote.adopt`, so a single-client device sees one
  connection) → load the app. Three consequences worth knowing: (a) `import
  Device` resolves at app-document COMPILE time, so a host script must precede it
  — hence the **new `addImportPath(dir)` global** (`lib/qore-runtime/import-path.*`;
  the startup import path list is otherwise fixed); (b) **no connection ⇒ no types
  ⇒ no UI** — an unreachable device exits nonzero instead of rendering (freeze on
  disconnect, §10.8, still applies once connected); (c) the relay **caches applied
  values and replays them on `register()`**, because proxies register when the app
  loads, i.e. after the connect-time dump. The device host sends the FILTERED
  projection (the client cannot reproduce the streamable test — it needs live
  values) plus `name` (the proxy type name, from the device's `objectName`; a QML
  document's own metaobject is `QObject_QML_<n>`) and `hash` (§10.14: a reconnect
  onto a changed interface logs, fires `Remote.interfaceChanged()`, closes and
  freezes — compiled proxy types cannot be regenerated in place). Tests:
  `tests/test-device-codegen.js`, `tests/tui/test-rung5-guard.sh`.
  **Binary modes LANDED (slice 1 step 3):** `qorejs --serve-state <device.qml>
  [host:port]` + `--remote-state <host:port> <app.qml>` are first-class flags
  (`runServeState`/`runRemoteState` in `app/qorejs/remote-mode.cpp`, alongside the
  screen seam's `runServe`/`runRemoteUi`, all four now sharing one
  `runEmbeddedJsHost`). The two example scripts MOVED to
  `app/qorejs/{serve,remote}-state-host.js` and are qrc-embedded; so are
  `lib/device-proxy.js` + `lib/device-remote.qml`, referenced BY PATH via
  `qt_add_resources(... BASE lib/ ...)` (one source of truth — the generator is
  still `require`d from disk by `tests/test-device-codegen.js`). Two findings
  worth keeping: (a) **the relay is copied out of qrc**, because a `qrc:`/`:/`
  require gives the module `__dirname == ":/qorejs"` — so
  `writeModule`'s `Fs.copy(__dirname + "/device-remote.qml")` is seam-agnostic
  and needed no change; the resource copy lands 0444, which makes its
  `Fs.remove`-before-copy load-bearing on a regeneration. (b) the C++
  `tracker.disableAutoQuit()` **replaced** the client script's 1-hour
  `setInterval` keep-alive. This also fixes a latent deployment hole: nothing
  installs `lib/*.js`, so before this the state seam only worked from a source
  checkout. Tests: `tests/test-qrc-require.js`, the three `test-rung5-*.sh`
  re-pointed at the flags, `tests/tui/test-remote-args.sh` extended. Docs:
  `docs/tui/15-device-state.md`.
  **Coverage + examples round:** two defects fell out of writing them. (a) **the
  `_`-prefix convention covered properties only** — the method allow-list was
  `iface.methods` verbatim, so a device's private helpers were callable by any
  peer (`proc-device.qml` published `_readText(path)`, an arbitrary-file read);
  the filter is now shared by properties/methods/signals, and only a RAW client
  can provoke it (the codegen drops `_` names), which is why
  `tests/tui/rung5-acl.js` speaks the wire by hand. (b) **the connect-time dump
  lands AFTER the app document loads** — proxies register during the load while
  the frame is in flight, so an imperative read in `Component.onCompleted` sees
  the zero value; bindings are unaffected (the relay replays on `register`), so
  it stayed invisible. Documented, not "fixed". Note `repl.interfaceOf` stays
  RAW: the `_` rule is the device host's publishing policy, not the descriptor's.
  New coverage: `test-rung5-acl.sh` (hostile raw client + single-client refusal),
  `test-rung5-reconnect.sh` (same-hash reconnect must RESUME — the guard test
  alone couldn't tell that from "refuses every reconnect"),
  `test-rung5-hostile.sh` (name collisions e2e), `test-rung5-standalone.sh`
  (binary + `qml/` copied out, run from `/` — the deployment claim),
  `fixtures/rung5-negative.qml`. Examples, each a composition test:
  `examples/device/proc-{device,app}.qml` (a real `/proc` device),
  `cli-app.qml` + `cli-tree.js` (`lib/cli.js` over a proxy — `cli.qobject`
  reflects any `Q_PROPERTY`+NOTIFY object and a generated proxy is one; only the
  write path needed an adapter, since assigning a proxy property stays
  client-side), and `local/Device/` (a hand-written module the REMOTE fixtures
  run against unchanged — the "same document runs locally" claim). `cli.verb`
  gained singleton support on the way (it was resource-only).
  **Log channel LANDED (§6.4) — slice 1 complete:** the device's log records ride
  the SAME state WebSocket (`{t:"log",rec}`), and the client narrows the
  subscription at the DEVICE with `{t:"logfilter",default,filters}`
  (`QOREJS_REMOTE_LOG`). Two new `Log` primitives carry it, and they are inverses:
  **`Log.callbackBackend(fn)`** (a deferred `LogBackend` whose sink is a JS
  function — a transport the plugin knows nothing about needs no new C++; the
  factory passes the engine in, since `QJSValue` has no public `engine()`) and
  **`Log.inject(rec)`** (a record from ANOTHER process entering the dispatch plane
  where `handler()` does — ring/stderr/backends/`logged()` — deliberately NOT
  re-emitted through `QLoggingCategory`, which would need a local category named
  after the remote's and let the local gate drop what the device chose to send).
  Client categories are `dev.`-prefixed. The relay stays transport-only: the
  client host connects its OWN `ws.message` slot beside the adopted relay.
  Two findings: shipping the device host's `▶`/`◀` frame echoes makes every frame
  log a frame (unbounded, one turn per hop) — muted per-category, plus an
  `m_inCallback` guard in `CallbackBackend`; and that category is NOT `"default"`
  but the host FILE's stem (qrc JS records get inferred too, quirk #35), so the
  mute is discovered at startup (log one record, read the ring tail) instead of
  hardcoded. `LogBackend::clearFilters()` is new (rules are additive; a per-peer
  subscription must reset). Tests: `tests/test-log-callback.js`,
  `tests/tui/test-rung5-log.sh`. Docs: `docs/tui/15-device-state.md`,
  `docs/qorejs/14-logging.md`.
  Deferred then: multi-client, TLS/auth, the same channel for the SCREEN seam
  (`--serve`/`--remote-ui`) — all three since LANDED (see below).
  **The multi-client blocker is FIXED (2026-07-27) —
  `plans/tui-remote.md` §10.5a.** It was never a V4 exception and never
  multi-client-specific: `new HttpServer()` is JavaScriptOwnership and
  `serve-state-host.js` holds it only in a local of `main()`, so a V4 GC pass
  destroyed the server — closing the listener and deleting every child
  `JsWebSocket` wrapper WITHOUT a `closed` signal, after which `ws.send` threw a
  `TypeError` inside a NOTIFY handler and that escaping throw wedged Qt signal→JS
  dispatch. Extra peers only supplied the allocation churn that triggered GC.
  Fix: **`GcPin` (`lib/qore-core/gc-pin.h`)** — "retained the tracker ⇒ holds a
  live resource ⇒ not collectable", applied inside every binding's
  `retainTracker`/`releaseTracker` pair (plus `JsFileSystemWatcher::syncTracker`
  and in-flight `JsNetworkAccessManager` requests); it remembers prior ownership
  so an already-`CppOwnership` server-side wrapper is never flipped. Regression:
  `tests/test-gc-pin.js`. **Multi-client LANDED on top of it** (§10.5 revised to
  shared-broadcast): the refusal is gone, `serve-state-host.js` keeps a `peers`
  list, and the device's NOTIFY/signal connections are **hoisted to process
  lifetime** and fanned out (per-peer connections would fire each NOTIFY once
  per client and leak a connection per client ever seen). Provenance suppression
  is per-peer (a `writer` naming the peer whose `set` is being applied — every
  OTHER peer still gets the update), and so is the log subscription: one
  `CallbackBackend` per peer, which needed a new **`Log.removeBackend`**
  (addBackend takes ownership, so a transient owner had no way to give it back).
  `sendTo` catches and `dropPeer` is the single idempotent exit, reached from
  `closed` AND from a failed send — a socket wrapper can die without emitting
  `closed`. Tests: `tests/tui/test-rung5-multiclient.sh`.
  The SCREEN seam's per-connection isolation (`Session`, §7.3) is unaffected.
  **Screen-seam session channel + TLS/auth + source serving LANDED (2026-07-28)**
  — one move, three deliverables. `--serve`/`--remote-ui` gained a **WebSocket
  transport, now the default** (`tcp://` opts back into the raw byte stream, kept
  for a peer that must not need the `Qore.HttpServer` plugin): a BINARY message
  carries the tty stream, a TEXT message the state seam's control vocabulary. The
  §7.1 framing rides unchanged inside the binary messages, so **`lib/tui` did not
  change at all** — the new piece is `WebSocketDevice`
  (`lib/qt-bindings/httpserver/web-socket-device.*`), a `QIODevice` view of a
  socket's binary channel handed to a `Session` as `ttyDevice` while the HOST
  keeps the socket, which is why the control channel needed no `Session` plumbing
  and no new `Screen` forwarders. On top of it: (a) the **log channel** (§6.4),
  opt-in via `QOREJS_SERVE_LOG` because `LogCore` is process-global — one engine
  per client, but a record carries no session identity, so a subscriber sees
  EVERY session's records (a disclosure between clients; true attribution would
  need a `LogRecord` origin field, not built); (b) **TLS** on both seams via the
  existing `listenTls` (`QOREJS_TLS_CERT`/`_KEY`) plus a new client-side
  `WebSocket.open(url, {headers, caFile, insecure})` — a credential belongs in a
  handshake header, never a URL; (c) **auth** as one hook,
  `HttpServer.setWebSocketAuth(fn)`, evaluated inside the EXISTING upgrade
  verifier, so a refused peer never reaches a socket wrapper, an engine or a
  `Session`; shipped policy is a bearer token (`QOREJS_REMOTE_TOKEN`) + an
  `Origin` allow-list (`QOREJS_ALLOW_ORIGIN`); (d) **source serving** (§10.3) —
  `--remote-state host:port` with NO document asks `{t:"srcget"}` and runs the
  reply, over the socket rather than `serveStatic` (an HTTP route would need its
  own auth check and TLS trust path). One finding worth keeping:
  `discoverOwnCategory` CANNOT be shared verbatim between hosts — the category is
  inferred from the emitting frame's file (quirk #35), so the probe must be a
  closure defined in the calling host; extracting it put the host's narration back
  on the wire. Shared halves live in `app/qorejs/remote-shared.js` (qrc). Tests:
  `tests/test-httpserver-{wsdevice,wsauth}.js`,
  `tests/tui/test-serve-{ws,log}.sh`, `test-remote-{auth,tls}.sh`,
  `test-rung5-source.sh`.
  **Per-session log attribution LANDED (2026-07-28)** — closes the screen seam's
  cross-tenant disclosure (one process-global `LogCore`, one engine per client).
  `LogRecord` gained an `origin`, stamped when a host opts in via
  `Log.trackOrigins(true)` — which `serve-host.js` now does UNCONDITIONALLY at
  startup, not inside the `QOREJS_SERVE_LOG` branch: gating it on the wire
  channel left an on-screen `LogView` unscoped in the default configuration
  (`Log.origin` empty ⇒ inert filter ⇒ every pane showed every client), the
  regression `tests/tui/test-serve-logview.sh` now pins; a per-peer backend narrows with
  `LogBackend::setOriginFilter` — kept OUT of `LogFilter` and NOT reset by
  `clearFilters()`, because the category rules are the peer's subscription while
  the origin is the host's containment. The mechanism worth remembering: the
  origin reaches the emission path as a **plain dynamic property**, so
  `qore-runtime` still does not link the dlopen'd host-portable `Log` plugin —
  `JsSession::setOrigin` writes `logOrigin` on the session's `QQmlEngine` and a
  qApp event filter in `LogCore` reads it off `qmlEngine(receiver)` before each
  delivery (the only thing that covers ASYNC records — a Timer/signal/promise
  callback has no host frame), while an RAII `OriginScope` parks the name on a
  qApp property around direct `load`/`evaluate`/`invoke` calls, which have no
  event at all. The INPUT path needed a third scope (found by writing the
  example, not by review): a served `Screen`'s `ttyDevice` is the HOST's socket,
  so a key handler's records were attributed to the host and silently dropped —
  `load()` now brackets the `readyRead` of any `QIODevice` initial property,
  connecting set-scope BEFORE the document exists and restore-scope after (Qt
  runs slots in connection order). Remaining limit is lossy, never leaky: a
  record emitted during an event delivered to some other host-owned object is
  attributed to the host. Test: `tests/tui/test-serve-origin.sh`. The same leak existed one layer up:
  **`LogView` binds `Log.history()`, the PROCESS ring, not a backend**, so a
  viewer inside a served document saw every other tenant; it gained
  `originFilter`, defaulting to the new per-engine `Log.origin` (a QML singleton
  is per-engine, so a served document reads its OWN session's name; empty — hence
  inert — in a single-engine host or with tracking off). Test:
  `tests/tui/test-logview-origin.sh` (headless, `QOREJS_TTY=buffer`, asserts on
  the view's `rows` so it needs no pty/pyte — note a fixture that calls
  `Log.muteChain(true)` also mutes its own `print`). Example:
  `examples/tui/remote-logview.qml` — a served TUI with its own log pane, which
  is where a log viewer has to live on THIS seam (the `--remote-ui` client is a
  dumb ANSI renderer with no local widget tree); it needs no env var, since
  `QOREJS_SERVE_LOG` governs only the WIRE channel.
  **`test-rung5-multiclient.sh` flake FIXED (2026-07-28) — it was the fixture,
  not the seam.** `ledOn` is one property on one shared device object and
  `toggleLed()` mutates it, so `rung5-check.qml`'s `toggleLed() === true` +
  read-back assertions assume exclusive ownership; two peers interleave and the
  second one back legitimately gets `false`. The device executed both calls and
  each peer got its own call's value — nothing lost, nothing misrouted (the
  earlier "connect/reply race" diagnosis was wrong). Rule: **a multi-client test
  may only assert peer-LOCAL invariants** — shared read-only state and broadcasts
  are fine, mutating shared device state is not. New
  `tests/tui/rung5-check-concurrent.qml` keeps stream+signal and swaps the method
  mechanic to `echo(token,"x")` with a per-peer random token (pure, and a
  stronger check: a misrouted or miscorrelated reply now fails it);
  `rung5-check.qml` keeps toggle/write for the single-client tests.
  **Per-peer authorization LANDED on the STATE seam (2026-07-29) —
  `plans/remote-authz.md` §1–§5:** in-band `hello`/`welcome` identity (the device
  withholds `iface` until the peer identifies), a deployment principal table
  (`QOREJS_REMOTE_TOKENS` env / `QOREJS_REMOTE_ACL` JSON, principal == role), and
  a document `_acl` (member → required role, string/array/`{read,write,signal,
  call}` object form; flat roles, no hierarchy; `_authorize` escape hatch narrows
  only). Four enforcement points: per-principal `iface` projection (+ projected
  `hash`), NOTIFY/signal fan-out filter, inbound `set`/`call` re-check (read-
  denied ⇒ hidden; write/exec-denied-on-readable ⇒ `{t:"error",code:"forbidden",
  name}`), and the per-peer `logfilter` clamped to the principal's category grant.
  `srcget` is its own `src` capability. Zero-config + legacy single-token paths
  unchanged (full surface, no `hello` wait). The client presents its credential
  in-band as `{t:"hello",token,proto:1}` (ignored by a non-authz host). Tests:
  `tests/tui/rung5-authz.js` + `rung5-authz-log.js` (raw-wire, per-role) under
  `tests/tui/test-rung5-authz{,-log}.sh`; fixture `fixtures/device-authz.qml`.
  **Review follow-ups (2026-07-30), four of them security-relevant.** (a) The
  principal table was a plain `{}` keyed by the peer's token, so a token of
  `constructor`/`toString`/`__proto__` hit an INHERITED member: truthy ⇒ welcomed
  with an undefined role, hello timeout cleared, and a log backend attached with
  an undefined (⇒ unrestricted) grant — an unauthenticated peer receiving the
  device's whole log stream, verified live. The table is now null-prototype and
  every resolution goes through `shared.lookupPrincipal` (own-property + shape
  check). (b) The `@` full-surface principal was documented but never created,
  and the two layers are independent — `QOREJS_REMOTE_TOKENS` alone installs NO
  upgrade gate, while adding `QOREJS_REMOTE_TOKEN` for the gate then rejected
  every peer at `hello`. The legacy token is now admitted as `@` when it sits
  beside the table, and since the gate secret is SHARED it cannot also name a
  peer: a client sends it in the header and its identity in the new
  `QOREJS_REMOTE_PRINCIPAL_TOKEN` (defaults to the old var). Host warns when
  authz runs with no upgrade gate. (c) A grant glob's `.` was unescaped, so
  `dev.net` covered `devXnet` — over-grant, the leak direction. (d) The per-role
  projection cache froze a dynamic `_authorize` at first connect while the other
  three enforcement points stayed live; the cache is now disabled when the
  document defines one. Plus: enums are projected like readable members
  (`iface.enums` used to reach every role), `_acl` lookups are own-property,
  malformed principal entries warn instead of vanishing, and unidentified peers
  are capped (`QOREJS_MAX_PENDING`, default 8). One test-harness trap found on
  the way: `exit(1)` is DEFERRED (quirk #7), so a raw-wire client that did not
  `return` after it still printed its `ALL PASS` line and the shell grep read a
  false green — that is what hid (c). New coverage: `proto` mode (prototype-key
  token), the gated/`@` combined config, the near-miss category grant.
  **SCREEN-seam authorization LANDED (2026-08-05, `plans/remote-authz.md` §6).**
  The screen seam has no metaobject to gate, so identity arrives as a `hello`
  TEXT frame (the same `{t:"hello",token,proto:1}` the state seam uses, ignored
  by a non-authz host), resolved through the shared `lookupPrincipal`; the host
  withholds the `Session` until hello (pending cap `QOREJS_MAX_PENDING`, 5 s
  timeout), then `Session.load`s it with `principal` as an initial property (a
  document branches on it during creation) and an optional `principal → app.qml`
  map (`QOREJS_SERVE_DOCS` env / `doc` field on a `QOREJS_REMOTE_ACL` JSON entry,
  JSON supersedes env, unmapped ⇒ argv fallback). The principal's category grant
  clamps the `QOREJS_SERVE_LOG` channel via the same seam-agnostic
  `attachLogBackend`/`applyLogFilter`. `tcp://` is refused under authz — it
  bypasses `HttpServer`/`installAuth` entirely, so it carries neither a hello nor
  an upgrade gate. The client (`remote-client.qml`) sends hello in `onLink`
  before the §7.1 binary handshake; the host consumes the buffered binary
  (`0x03` + keys) once the session exists. Tests:
  `tests/tui/test-serve-authz{,-doc,-log}.sh` (+ `fixtures/serve-authz-{app,
  doc-a,doc-b}.qml`, `serve-authz-client.js`).
  Still deferred: finer-than-role (§7 — revocation, audit trail, rate limiting
  beyond the pending cap).
- **Terminal abstraction** — `plans/tui-terminal-abstraction.md`: decouple
  Screen from fd 0/1 via TuiAnsiTty (low) + TuiTerminal (high, cells
  interface). **Slices A, A.1, A.2, B, §5.2 LANDED** (`lib/tui/terminal/ansi-tty.h` +
  `local-ansi-tty.{h,cpp}` + header-only `headless-ansi-tty.h` +
  `buffer-ansi-tty.h`): `TuiAnsiTty` interface + three impls; the
  `TuiScreenBase` ctor picks `LocalTtyAnsiTty` (interactive) or `HeadlessTty`
  (piped/non-tty: fixed 80×24, fd-1 pass-through, no raw/signal/stdin) on
  `isatty(stdout)`, or `BufferAnsiTty` (test double: captures writes, scripts
  `sendInput`/`sendResize`, `isInteractive()==true` so the input pipeline runs)
  under `QOREJS_TTY=buffer`, and `Screen`/`InlineRegion` route all fd/signal I/O
  through `m_tty` (behavior-identical, tests green). `Screen` exposes
  `Q_INVOKABLE ttySendInput`/`ttyResize`/`ttyCapturedOutput` forwarders so a QML
  fixture or JS driver can pilot a TUI headless — no PTY. The headless split
  means `LocalTtyAnsiTty` is interactive-only. **Slice B (the `TuiTerminal`
  cell layer) LANDED:** owns the tty + front/back `CellBuffer`s + `ColorTier` +
  `KeyParser` + escape timer + diff/force; `TuiScreenBase` parses bytes→events
  and renders cells→ANSI via `present()`. **§5.2 LANDED:** `log()` routes its
  post-scroll redraw through `present()` via `m_forceFull` (visually-identical,
  not byte-identical) — one flag unifies first-frame/resize/log. **§5 LANDED:**
  the two ~90% copy-paste `doRender` bodies collapsed into one concrete
  `TuiScreenBase::doRender()`; placement hooks are `overlaysSupported()` (gates
  `paintOverlays`) + `prepareRegion(termRows)` (inline clamp); `resized()` fires
  on the back/region dimension mismatch. Behavior-identical, tests green. **§7.1
  LANDED (StreamTty client handshake):** `StreamTty` parses a length-prefixed
  control protocol off `readyRead` (`0x01` keys / `0x02` resize / `0x03`
  handshake-JSON `{cols,rows,tier}`); the handshake sets size + colorTier +
  `TuiAnsiTty::ready()` (default true) and writes `kEnterAlt` at handshake time
  (not `start()` — the socket is unconnected at componentComplete in the loopback
  topology); `ready()` gates `TuiScreenBase::doRender()` so the first frame
  renders on the handshake's `sizeChanged` (no stale 80×24); `colorTierChanged()`
  refreshes the cached tier + forces a full re-emit. Peer is qorejs-speaking;
  raw-terminal/NAWS bridging stays the tui-remote WebSocket rung. Covered by
  `tests/tui/test-tui-streamtty{,-restore,-closed,-resize}.sh`. **`LocalTerminal`**
  (QML_NAMED_ELEMENT, `import Tui`) is the script-facing handle on the LOCAL
  controlling terminal for a non-`Screen` program — it composes `LocalTtyAnsiTty`
  (RawMode termios + alt-screen + crash-safe atexit/signal restore + stdin
  QSocketNotifier + SIGWINCH) and re-exposes it as `start`/`stop`/`cols`/`rows`/
  `write` + a binary-safe `frame(type,payload)` + `input`/`resized`/`closed`
  signals — the pieces a script needs that qorejs doesn't expose to JS (raw
  termios, async byte-stdin, raw stdout). Used by `examples/tui/remote-screen-
  client.qml` to drive a `remote-screen.js --serve` host interactively.
  **§7.4 host plumbing LANDED:** qorejs `--serve <app.qml> [host:port]` (default
  `0.0.0.0:4242`) + `--remote-ui <host:port>` are first-class binary modes —
  embedded qrc docs (`app/qorejs/serve-host.js` + `remote-client.qml`, mirroring
  `repl-tui.qml`) loaded by thin `runServe`/`runRemoteUi` (`app/qorejs/remote-mode.cpp`);
  network stays in the dlopen'd `Qore.Network` plugin so the host still links only
  Core+Qml. Covered by `tests/tui/test-serve-remote-ui.sh`.
  **§6 registry LANDED earlier** (the doc's status block is authoritative):
  `s_active` is gone — `tui-screen-base.h` holds a `QSet<TuiScreenBase*> s_screens`
  plus a dedicated `s_consoleScreen`, and the guard is relaxed to
  one-CONTROLLING-TERMINAL-per-process (`TuiAnsiTty::ownsControllingTerminal()`),
  so StreamTty/Buffer/Headless screens multiply on one loop.
  **§7.3 LANDED (2026-07-27) — per-connection engine isolation, main-thread
  multi-engine.** New JS global `Session` (`lib/qore-runtime/session.{h,cpp}`,
  registered beside `Worker` in `runtime-setup.cpp` — only qore-runtime knows
  `installRuntimeOn`): an isolated `QQmlEngine` per connection over the host's ONE
  `EventTracker` (quirk #22), `installExitGlobal`/`installPosixSignals` off so a
  session cannot kill the host, and a live-engine cap
  (`RuntimeOptions::maxSessions`, env `QOREJS_MAX_SESSIONS`) that yields an
  INVALID session + `errorString` rather than throwing, so a server refuses a
  connection gracefully. `--serve` gives every client its own session
  (`serve-host.js`; a `QQmlComponent` is engine-bound, so each session compiles
  the document — the startup fail-fast is `Session.compile`). Three rules the
  design turns on: (a) **a `QJSValue` never crosses engines** — `Repl` returns
  `QJSValue`, so `Session` forwards `evaluate`/`evaluateLogged`/`complete`/
  `signature` through `QVariant` instead of exposing its `Repl`; (b) the host
  never holds a pointer into the session's object graph — a document's signals
  arrive through a generic `on(name, cb)` relay (a moc-less `qt_metacall`
  override, QQmlBoundSignal in miniature), and `load()` applies props via
  `createWithInitialProperties` so a `Screen` sees `ttyDevice` BEFORE
  `componentComplete`; (c) `destroy()` defers teardown one loop turn (it is
  normally called from inside a relay callback, i.e. inside a signal emitted by
  the graph being deleted) and the host MUST keep a reference to every live
  session (JS ownership). Cost, documented not engineered around (wui §9.6a):
  one session's SYNCHRONOUS work stalls all of them. Also made explicit: a Screen
  only exits the process on Ctrl-C when its tty `ownsControllingTerminal()` — a
  served client's Ctrl-C ends its own session, and a served document with no
  `done()` falls back to `interrupted`. Tests: `tests/test-session.js`,
  `test-session-cap.sh`, `tests/tui/test-serve-multiclient.sh`.
  Remaining: worker-guard dissolution (§6, moot while main-thread-only),
  thread-per-connection (§7.3's other half, deferred with wui §9.6a), and §5's
  deferred sub-parts (regionHeight/clearOnExit → `TuiTerminalConfig`,
  `overlaysSupported()` → terminal capability — no dedup gain).
- **Scaling** — `plans/tui-scaling.md`.
- **Styled text** — `plans/done/tui-styled-text.md`: **DONE.** Per-character
  style runs: Layer 1 (`Label.spans`, `List.highlightRanges`,
  `TuiPainter::styledText`) + Layer 2 (`Label.markup` compiles BBCode
  `[b][dim][i][u][rev]`/`[fg=#RRGGBB]`/`[/]` to `text`+`spans` on assignment;
  the TuiQml default skin reads those host props unchanged). Known limitation:
  spans are ignored when `wrap: true` (offsets across wrapped lines is a TODO —
  see `plans/tui-additional-widgets.md` §7).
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
- **Interactive hosting** — `plans/interactive-hosting.md`: A (CLI REPL) and
  B (embed `installRuntimeOn` + shared-tracker multi-engine) both LANDED; the
  REPL is `qorejs -i` over the shared `Repl` core (exposed to JS as the global
  `repl`, so a telnet/Tui front-end reuses the same `evaluate`/`evaluateLogged`).
  C's **socket-REPL sample** landed as two interchangeable front-ends over that
  core: `examples/telnet-repl.js` (JS, via the `QTcpServer` binding) and
  `examples/embed/console-server.cpp` (C++, plain `QTcpServer` +
  `installRuntimeOn`). Both echo synchronous results AND console.log/print over
  the socket via `repl.evaluateLogged` (captures Qt messages per eval; only
  later async settlement still hits host stdout). Covered by
  `tests/test-telnet-repl.js` + `tests/test-console-server.js`. **D's local
  slice LANDED (2026-06):** `qorejs -i` on an interactive TTY now loads a Tui
  front-end (`app/qorejs/repl-tui.qml`) for line editing + Up/Down history +
  multi-line, over the same `repl` core (`repl.isComplete` shares the balancer);
  cooked-mode remains the piped/non-TTY fallback (see the REPL section above).
  **C's production shape LANDED (2026-07-27), main-thread variant:** every
  connection gets its own engine over the one process tracker —
  `examples/telnet-repl.js` through the new `Session` global,
  `examples/embed/console-server.cpp` by calling `installRuntimeOn` per
  `ConsoleSession` (the C++ shape an embedder copies). A global set on one `nc`
  session is invisible on the other; dropping one leaves the other usable
  (`tests/test-telnet-repl-isolation.js`, extended `test-console-server.js`).
  Remaining: thread-per-connection (deferred with wui §9.6a — build it once, for
  both); D's remote/multiplexed transport half (telnet IAC; the Screen-guard
  half of that is done — see the terminal-abstraction entry).
- **TUI from the REPL** — `plans/tui-from-repl.md`: **LANDED (2026-07-28)**, the
  local half of interactive-hosting D. A modal TUI launched *from inside*
  `qorejs -i` as a front-end modal, not fd seizure: the new **`tui` global**
  (`app/qorejs/tui-host.{h,cpp}`, installed ONLY by `runReplTui` — cooked-mode/
  telnet/embedded hosts leave it undefined, which is the feature-detect) gives
  `open(url[, props]) -> Promise` / `close()` / `busy()`. `Repl::evaluate` is
  SYNCHRONOUS inside the submit handler, so `open` cannot block: it stores
  resolve/reject (a JS Promise shim, the `QHostInfo` pattern — no signal in this
  tree carries a `QJSValue`) and emits `modalRequested(url, props)` QUEUED, so
  `repl-tui.qml` swaps its prompt only after the whole evaluate unwinds. The
  modal contract is `examples/dialog.qml`'s: `signal done(var result)`, one close
  funnel, never `Qt.quit()`. Nesting rejects; Ctrl-C cancels the modal, not the
  session; a document with no `done` is refused rather than wedging the prompt;
  bare names resolve CWD-then-import-path (no `__filename` at a prompt).
  **The fullscreen tier came from the terminal layer, not from a second Screen**
  (which the one-controlling-terminal guard would refuse):
  `TuiTerminal::setPlacement()` flips Fullscreen↔InlineBottom live — alt-screen
  enter/leave, `setAltScreen` on the tty so LocalTty's signal-safe restore stays
  correct mid-modal, forced full re-emit at the new `originRow` — surfaced as
  `InlineRegion.fullscreen`. `overlaysSupported()` is now a TERMINAL capability
  (`supportsOverlays()`), so a `Popup` works while the region holds the screen
  and is refused again when it returns; `log()` buffers while fullscreen (no
  scrollback) and replays on the way back. Two defects fell out of building it:
  **`~TuiItem` never cleared the screen's raw `m_focusedItem`/`m_mouseGrabber`**,
  so destroying a focused item — exactly a modal's teardown — segfaulted the next
  key dispatch (`TuiScreenBase::itemDestroyed`; `test-tui-focus-destroy.sh`
  reproduces the crash without the fix), and **`createObject(parent)` only sets
  the QObject parent** — the declarative `data` default property is what routes
  an item into the visual child list — hence `TuiItem::adopt()` + a public
  `grantInitialFocus()` (a dynamically created item has no screen when its
  `focus: true` is applied). Tests: `tests/tui/test-repl-modal.sh` (pty),
  `test-tui-placement.sh`, `test-tui-focus-destroy.sh`. Example:
  `examples/repl-picker.qml`. Docs: `docs/qorejs/08-repl.md`.
  Remaining: nested modals (refused, not stacked) and the cooked-mode upgrade
  (deliberately not built — feature-detect instead).
- **Hierarchical CLI framework** — `plans/hierarchical-cli.md`: a RouterOS-style
  modal command interface (navigate the command tree like a filesystem; context
  `?`/Tab; a synthesized `print`/`add`/`set`/`remove` verb set; pluggable
  array/SQL/QObject/live backends; `cli.verb` works on resource AND singleton
  nodes) as a pure-JS module (`lib/cli.js`) — a
  front-end-agnostic peer to the `repl` core, hostable by the same line/TUI
  front-ends. Largely LANDED: tree + CRUD verbs + selector grammar, the four
  backends, `js` REPL interop, `export`/`import` round-trip, the Tui line host
  (`cli.runTui` + opt-in ANSI coloring), change notification
  (`core.subscribe` + backend `onChanged`; the qobject backend wires `Q_PROPERTY`
  NOTIFY signals surfaced by `Repl::schemaOf`), and the schema-driven TUI
  projection (`cli.runView` / `lib/cli-view.qml`: fullscreen tree + table + form
  over the model, live-refreshed via `subscribe`; ships with per-cell-styled
  `Tui.Table` — a cell may be `{text, fg?, bg?, attrs?}`), and the **modal seam**
  (`core.openModal`/`setModalHandler` + the `lib/cli-tui.qml` handler): a verb
  can hand the front-end a fullscreen document over the CLI's own prompt, the
  `plans/tui-from-repl.md` contract (`signal done(var result)`, one close funnel,
  never `Qt.quit()`) with no C++ — see the RTT entry for the first user.
  **Wui projection LANDED (2026-10-03, `plans/done/cli-wui.md`)** — the third
  front-end: the pure-QML **`CliWeb`** module (`lib/cli-web/CliView.qml`,
  `import CliWeb`, zero C++ — the LogView packaging) over `qorejs --serve-web`.
  The served DOCUMENT builds the core by `require` (a `QJSValue` never crosses
  session engines) and binds `CliView { core; path: router.path }` — the cli
  path IS the URL (plain `<a href="#/net/...">`, deep links/back work). Nav,
  keyed-Repeater tables (`exec('print')`, bool cells `on`/`off` classes), a
  schema-driven `Form` for add/set/typed verbs (dirty-only set, field errors
  under the field), inline remove confirm on the keyed delegate, a button per
  custom verb (+ an args line for free-form ones), export; live via
  `subscribe` push + opt-in `pollMs` (an unchanged re-read costs ZERO frames —
  keyed identity + the sync core's value dedup). Two security rules: the view
  calls `core.exec` only, never `dispatch`, so `js`/`import` are unreachable
  from a browser; and `readOnly` (from `Page.principal`) means the write
  controls are never CREATED — every write subtree sits behind a count-model
  `Repeater`, since a hidden control is clickable by a hostile client and an
  absent one is not. Core additions it forced: **`opts.ids`** on set/remove (a
  row named by the id the view rendered — exact `String(id)` match, a missing
  id fails the call; fixed the same index race in `cli-view.qml`), **typed
  custom-verb params** (a schema-shaped `params` object is validated + coerced
  + defaulted before `run()` on every front-end; an array stays free-form),
  and a backend **`caps`** hint (`cli.live` declares add/remove off; the view
  omits those controls — a hint, the throws stay the enforcement). One WUI
  patcher defect fell out: an event flushed only ITS OWN node's pending
  write-backs, so a Save button clicked within the debounce window after
  typing in another field beat the typed value — `lib/web/wui.js` now
  `_flushAll()`s before every event and hook emit (wui.md §9.16). Under
  `--broadcast` navigation is shared (one click moves every viewer) — a shared
  screen, not independent admins. Example: ONE tree,
  `examples/wui/admin-tree.js` (live `/proc`, a SQLite file, a qobject
  singleton over `examples/wui/AdminDevice.qml`), behind
  `examples/wui/cli-admin.qml` AND `examples/cli-admin.js`
  (line shell / `--view` / one-shot). **The module brings its own CSS**
  (`lib/cli-web/web/cli.css`, scoped under `.cliweb`, themed by `--cliweb-*`)
  through the general mechanism below. Docs: `docs/wui/cli-web.md`. Tests:
  `tests/tui/test-wui-cliweb.sh` (`wui-dom-check.js` modes `cli`,
  `cli-write`, `cli-hostile`, `cli-admin`). Gaps recorded in wui.md
  §9.14–9.18 (module-provided assets, dialog, default-valued `Option`,
  per-viewer state under broadcast).
- **WUI — web apps in QML** — `plans/wui.md`: a third QML widget world
  (`import Wui`) targeting the browser DOM, as `Tui` targets the terminal.
  Reuse the language, not QtQuick: Layer-1 HTML-mirroring elements +
  `Repeater`/`Router`/`Viewport` (`Fetch` dropped 2026-10 — `Qore.Network`'s
  declarative `NetworkAccessManager` is the fetch story; `Viewport` relays a
  discrete `breakpoint`, never a continuous `width`). Chosen architecture: server-side
  qorejs document + WebSocket tree-sync + thin framework-free JS DOM patcher
  (LiveView/Blazor-Server model) — structurally tui-remote's rung-4 scene seam
  with a second vocabulary (no layout engine needed: Yoga ≡ CSS flexbox).
  TodoMVC sketch as vocabulary test (V4-probed — no object spread, quirk #37).
  **Designed, not implemented** (2026-07): most §9 questions decided — keyed
  Repeater reconciliation (reusing tui-remote's `NodeReparent` for reorder),
  attribute/event codegen table + enums, sessions (per-connection default +
  broadcast, main-thread engines over one shared tracker), auth (cookie at
  upgrade via the existing `addWebSocketUpgradeVerifier` + Origin check) +
  seven-rule inbound whitelist, reconnect (grace timeout + dumb re-dump +
  client-side form recovery), named client hooks (LiveView-style), naming
  (`Wui`, tag-verbatim elements, DOM-property attrs, Qt past-tense signals).
  Transport already exists (`Qore.HttpServer` ws/serveStatic/listenTls).
  **2026-10 refresh (§11):** the substrate it assumed "later" landed for the
  tui-remote seams — `Session`, the state seam's JSON `t:` frames, multi-client
  fan-out, per-peer authz, `setWebSocketAuth`. Consequences: (a) **the sync core
  is C++ inside the document's engine**, owned by `Page`, behind a duck-typed
  channel passed as an initial property (the screen seam's `ttyDevice` shape) —
  `Session` forbids the host from walking a per-connection graph, and the channel
  keeps `Wui` from linking `Qore.HttpServer`; host = a `--serve-web` sibling of
  `serve-host.js`; tree frames extend the `t:` vocabulary (`ins`/`rm`/`mv`).
  (b) **browser auth is still owed**: the shipped `installAuth` policy is an
  `Authorization: Bearer` header a browser cannot send on a WebSocket handshake —
  WUI needs a cookie policy through the same hook, plus the upgrade request
  exposed on the server-side socket wrapper (today it has only `send`) so the
  principal reaches `Session.load(url, {principal})`. (c) proposed **rung 0
  first**: a ~200-line browser client for the EXISTING `--serve-state`
  protocol + plain HTML — niche value now, and it burns down cookie auth, qrc
  serving and reconnect before any tree-sync exists. Also: a testing story
  (in-qorejs mirror client + env-gated headless-Chromium smoke), and the TodoMVC
  sketch fixed where it broke its own rules (`visible` name clash, no
  `keyField`, handler reading the server mirror instead of the payload).
  **Rung 0 slice 1 LANDED (2026-10-02)** — a browser on the state seam: the
  `--serve-state` port also answers HTTP. `/_qore/device-client.js`
  (`lib/web/`, a framework-free client: `state`/`watch`/`set`/`call`→Promise/
  `logFilter`, jittered reconnect, same-hash resume, stop on a changed interface
  or 4001) and `/_auto/` (a page generated from the `iface` frame) ship in qrc;
  `/` is `--web-root` > the document's `_webRoot` > the generated page, and a
  NAMED root that is missing/has no `index.html` fails startup. Two findings:
  (a) **every host now refuses a foreign `Origin`, zero-config included**
  (`installAuth`, both seams — CSWSH); the host's own page passes only when
  addressed by IP literal or `localhost`, since DNS rebinding forges a matching
  `Host` for a NAME; (b) `serveStatic` serves a `:/` root unchanged — no C++.
  Tests: `tests/tui/test-wui-rung0.sh` (+ `wui-client-check.js`, the library
  run in qorejs over a browser-WebSocket shim; `QOREJS_WEB_SMOKE=1` adds
  headless Chrome). **Slice 2 LANDED (2026-10-02) — browser login**:
  `/_qore/login` trades an existing deployment token for an `HttpOnly`/
  `SameSite=Strict` cookie `qore_session_<port>` (HMAC-SHA256 over principal +
  expiry + the principal's CURRENT token, key `QOREJS_WEB_SECRET` or random per
  process); `installAuth(server, warn, sessions)` takes the cookie only beside an
  acceptable Origin and 401s a cookie-less browser on any credentialed host; the
  authz host reads the principal off the new **`JsWebSocket.requestHeaders()`**
  (Qt keeps the handshake headers on the accepted socket — the hook/handler
  correlation needed nothing stashed) and skips `hello`. The client probes
  `/_qore/session` after a pre-frame failure (refused and down are the same 1006
  in a browser). Side findings: a route descriptor's `headers` used to REPLACE
  the header set, dropping `type`'s Content-Type (fixed); new
  `QMessageAuthenticationCode` global (HMAC). Tests: `test-wui-rung0.sh` §5,
  `test-qmessageauthenticationcode.js`, `test-httpserver-descriptor.js`.
  **Rung 1 slice 1 LANDED (2026-10-02) — `qorejs --serve-web` (§11.6):** the
  `Wui` plugin (`lib/wui/`, pure Core+Qml, `import Wui`): ONE C++ base
  `WuiElement` (= `Element`) + `Page` + the C++ sync core `WuiSync` (inside the
  session engine, over a duck-typed `channel`, §11.2); every other element is a
  GENERATED `.qml` file (`lib/wui/elements/`, `qorejs lib/wui/codegen.js` from
  `lib/wui/wui-schema.json` — the §9.4a table, also embedded for the whitelist
  and sent to the browser as the first frame). Host
  `app/qorejs/serve-web-host.js` (one `Session` per WebSocket, socket = the
  Page's initial `channel`, principal from the session cookie); browser
  patcher `lib/web/wui.js` + shell `lib/web/wui/index.html`. §9.1a mechanisms
  (provenance, epochs, payload values) and §9.9b rules 1–6 are in. Two findings:
  `isSignalConnected` sees QML `onX:` handlers (= the listener set AND the
  whitelist), and a C++ `setProperty` keeps a `value: page.draft` binding.
  Tests: `tests/tui/test-wui-rung1.sh` (the real `wui.js` against a fake DOM in
  qorejs, a hostile raw client, login, Chrome smoke). Docs: `docs/wui/`.
  **Rung 1 slice 2 LANDED (2026-10-02) — keyed `Repeater` + TodoMVC (§11.7):**
  `WuiRepeater` (`Repeater`, a QObject, not a node) over a pure reconciler
  (`lib/wui/wui-reconcile.h`); an element's `data` keeps SLOTS (elements +
  Repeaters, in order) and `childElements()` is their expansion, so delegates
  sit between static siblings and one model change is one child-list diff.
  Four findings worth keeping. (a) **`model` is a `QJSValue` property** — a
  `QVariant` one would turn the JS array into a `QVariantList` and lose object
  identity; with it, `strictlyEquals` skips untouched entries entirely (the
  `map`-returns-the-others idiom ⇒ a toggle costs ONE `prop` frame). (b) The
  sync core now **dedups by value** per node/prop (a re-run row binding or a
  QML `var` property notifies without changing anything); a client write
  updates the cache too. (c) Delegates are `deleteLater`'d (a row is removed
  from inside its own handler) and CppOwnership (QML `destroy()` refused, as in
  QtQuick). (d) **`Element.focus()` is built in** (down frame `{t:"focus",id}`,
  held until the element's `ins` when called early) — TodoMVC's edit field
  cannot exist without it; other imperative calls stay §9.8a hooks.
  `Input.escapePressed(value)` added. The §6.5 acceptance test is
  `wui-dom-check.js todo` against `examples/wui/todo.qml`: a half-typed edit
  survives other rows' toggle/remove (node, value, focus).
  **Rung 1 slice 3 LANDED (2026-10-02) — routing, viewport, resume, broadcast,
  `html` (§11.8); rung 1 is complete.** The restructuring that carried it:
  **`WuiSync` is the DOCUMENT's (created with the Page, lives as long), and a
  channel is a PEER** — the registry (ids, last-sent values, epochs) keeps
  tracking with no peer attached, a joining peer is dumped it, changes fan out.
  So resume = `Page.attach(newSocket)` (same ids, `ins.epochs` ⇒ the browser's
  recovered draft loses to a server write it missed), broadcast = N peers
  (`--broadcast`, `Page.viewers`; provenance per peer, the others get the write
  WITHOUT an epoch), and one idempotent `dropPeer`. A policy close must hit the
  wire BEFORE the page reports the drop (the host's teardown would close with
  1000 first). `{t:"env"}` handshake before the dump when a Router/Viewport
  exists, so a deep link in a narrow window paints right the first time.
  `Router` (hash default / `Router.Path` with link interception + the new
  `serveStatic` SPA fallback) and `Route` (lazy slot; shares the new `WuiSlot`
  base with `Repeater`); `Viewport` is an INSTANCE with app-named breakpoints
  (`matchMedia` in the browser, one frame per crossing), not §5.3's singleton.
  Host: `{t:"session",id,resumed}` → `sessionStorage` → `?resume=` within
  `QOREJS_WEB_GRACE` (30 s) for the same principal; a session that still looks
  attached is PINGED (pong ⇒ a live duplicated tab ⇒ fresh instance; silence ⇒
  a blip the server missed ⇒ takeover, old socket closed 4002 ⇒ that tab stops,
  no ping-pong — tested by SIGSTOPping a client); violations end the session
  without grace. §9.2 decided: sanitized **`html`** (band 1) built by an
  allow-list tokenizer with `createElement`, never `innerHTML`, plus
  `escapeHtml()`. Tests: `wui-dom-check.js` fake window + `route`/`path`/
  `resume`/`grace`/`broadcast` modes; Chrome smoke adds a path-mode deep link.
  Example: `examples/wui/dashboard.qml` (live `/proc`, path routes, deep links,
  Viewport, a `--broadcast` notice board), whose first real-browser look found
  two defects: relative stylesheets broke on deep links (fixed: `<base
  href="/">` in the shell) and `Router.match()` returned `undefined` (an invalid
  `QVariant` is undefined in JS, not null). **Chrome smoke runs over CDP now**
  (`tests/tui/chrome-cdp.js`): `--dump-dom --virtual-time-budget` does not wait
  for WebSocket traffic, so it snapshotted round-trip pages empty — a flake the
  old retry loop hid.
  **Rung 2 slice 1 LANDED (2026-10-03) — client hooks (§9.8a → §11.9):**
  `Element { hook: "name" }` + `Page.scripts: ["hooks.js"]`, where
  `Wui.hook(name, {mounted, updated, destroyed, received})` registers a
  per-node template (`Object.create`, `this.el`, `this.emit`). Document → hook:
  state via props (`attrs`), events via `Element.push(name, data)` (`{t:"push"}`,
  broadcast to live peers, dropped with nobody watching — incl. everything
  pushed while the document was built). Hook → document: `this.emit(sig,
  data)` (`{t:"hook"}`), rule 7: a signal declared above every C++ level of
  the element's class, not a schema event, not a NOTIFY, handled, ≤1 `var`
  arg. Object payloads lose key order (`QVariantMap`). `mounted`/`updated`
  batch per animation frame, held until `ready` during a dump; a late
  `Wui.hook()` mounts waiting nodes. Example: `examples/wui/hooks.qml`
  (log tail, canvas chart, clipboard). Tests: `wui-dom-check.js
  hooks`/`hooks-hostile`, Chrome smoke.
  **Rung 2 slice 2 LANDED (2026-10-03) — adopt-and-patch resume (§9.13a →
  §11.10), browser-only:** a resumed re-dump (same ids) is matched to the kept
  DOM by id+tag instead of rebuilding — only differing props applied (absent =
  default, `defaultOf(spec)`), listeners diffed, an in-place element never
  moved (moving blurs), unclaimed nodes swept at `ready`. Focus, caret,
  drafts, scroll and mounted hooks survive a reconnect; a newer epoch still
  wins over a draft; `_snapshot`/`_recover` remains for reloads. Shell exposes
  `window.wui`. Tests: `resume` mode (same element, no blur, swap/reorder/
  default-reset patched), Chrome smoke (TodoMVC focused draft, hooks log scroll).
  **Module-provided stylesheets LANDED (2026-10-03, wui.md §9.14):** any
  element takes `styles: [urls]`; the patcher merges every live element's
  `styles` into `<head>` before `Page.stylesheets` (app rules win), dropping a
  sheet with its last element and reconciling `<link>`s by href (no unstyled
  flash, resume keeps them). `--serve-web` mounts the `web/` folder of every
  module its startup compile loaded at `/_qore/mod/<URI path>/`
  (`qt_add_qml_module(... RESOURCES web/x.css)` → qrc `:/qt/qml/<URI>/web/`) —
  that folder only, never the module's QML. So a Wui component library ships
  its look with its markup. Tests: `wui-dom-check.js dom` (order, dedup,
  removal, identity of an unchanged link), `resume` (sheets survive adopt),
  `test-wui-cliweb.sh` (served / not-served URLs, CliView's sheet in `<head>`).
  Next: SSR first paint (the adopt path's second caller), thread-per-connection.
- **QML logging** — `plans/qml-logging.md`: the host-portable `Log` plugin
  (`lib/log/`, pure Core+Qml, like `qore-qml`/`Tui`) sits behind Qt's message-
  handler slot as the dispatch plane over `QLoggingCategory` (the emission
  plane). LANDED: dispatch spine + JS `Log.get("net").inf(...)` factory,
  file→category inference, `Log.history()` ring, `log.hexdump()`, `LogBackend` +
  `FileBackend` + per-backend filters + `timestampMs`, and slice 4 — the
  **deferred flush** (coalesced main-thread `flushDeferred` per loop turn drains
  `deferred()` backends + fires a `logged()` change signal; synchronous backends
  still fire inline in the handler; `aboutToQuit` drains on exit) plus
  **`LogView`** (`lib/log-view/`, a **pure-QML** plugin — `import LogView` —
  composing `Tui.ScrollView` bound to `Log.history()` via `Log.onLogged`, NOT a
  C++ Tui subclass, so no cross-plugin C++ linkage; level-colored, category/
  level-filterable, auto-tailing). Fullscreen apps call **`Log.muteChain(true)`**
  so the stderr chain doesn't corrupt the alt-screen (records still reach the
  ring/backends/LogView); making that swap automatic is the §7 terminal-
  abstraction work. Wildcard per-backend filters LANDED (`setFilter` takes a
  glob key like `js.*`/`*`; exact beats glob, most-specific glob wins).
  Network backend (a) LANDED as the dlopen'd **`Qore.LogNet`** plugin
  (`lib/qt-bindings/lognet/`, `import Qore.LogNet` / `require('qore:lognet')`) —
  a `NetworkBackend : LogBackend` (`deferred()`), three axes: transport ROLE
  (`connect` dials a collector / `listen` binds + broadcasts to `nc`-style
  tailers), wire FORMAT (`line`/`json`/`syslog` RFC 5424 — `facility` prop,
  direct severity table, derived host/app/procid, category in STRUCTURED-DATA),
  FILTER (static
  per-backend + per-connection dynamic — a listen client sends a newline-framed
  JSON control line `{"default":"off","filters":{...}}` driving its own
  `LogFilter`, two-stage broadcast). Links `log-module` cross-`.so` for the
  `LogBackend` base (`$ORIGIN/../../Log` rpath), NOT `qore-core` — passive sink,
  host-portable (loads under qoreml). The filter matcher was extracted to a
  reusable `LogFilter` value (`lib/log/log-filter.*`, gained an `off`/`none`
  level). Tests: `tests/test-lognet{,-listen,-filter,-syslog,-syslog-udp}.js`.
  Remaining:
  (b) streaming over the SCREEN-seam session channel LANDED (2026-07-28, same
  as the state seam): records ride the served Screen's WebSocket as a TEXT
  frame beside the tty binary stream, opt-in via `QOREJS_SERVE_LOG`, with
  per-session attribution (`Log.trackOrigins` + `LogBackend::setOriginFilter`).
  `Log.callbackBackend(fn)` ships, `Log.inject(rec)` receives (see the
  tui-remote entry).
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
- **V4 quirks audit** — `plans/v4-quirks.md`: **the sweep is DONE (2026-07, Qt
  6.8.2)** — all 36 numbered quirks addressed: 24 re-probed with throwaway
  `probe-quirk*.h` classes (reverted before commit) or `qorejs -e` probes, 11
  coverage-mapped to the existing green test that re-checks them on a Qt bump
  (#4, #18/#19, #22, #24, #25, #27, #30, #31, #33, #36), 1 skipped (#34 —
  re-probing needs a throwaway `QML_ATTACHED` plugin and no shipped code calls
  an attached method since the `LOG.INF` sugar was killed). The premise held:
  four notes were REFUTED or merged (#1 inherited `Q_ENUM`s DO propagate, #3
  `.connect(fn)` DOES get all args, #9 merged into #32) and four sharpened (#10
  full `Array.prototype`, #15, #26, #28) — each had been costing a real design
  tax in mirrors, forwarders and renames. Regression: `tests/test-v4-quirks.js`.
  A doc sweep corrected the stale restatements of #1/#3/#9/#10/#26 across
  `docs/`. Not in the plan's Done list: **#37** (object spread rejected, array
  spread works), verified at discovery on 6.8.2 after the audit closed. What
  remains is standing, not scheduled: **re-probe on every Qt bump** — #2
  (`async`/`await`, QTBUG-58620) is the one worth watching, since it gates the
  `.then()`-chain discipline the whole tree is written in.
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
