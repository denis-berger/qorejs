# CLAUDE.md architecture + script modes — full text (2026-10-04)

Verbatim copy of the "Architecture decisions" and "Three script modes"
sections before CLAUDE.md was condensed. Read for the long-form rationale.

### Architecture decisions (fixed)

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
  migration that `plans/done/012-js-additional-bindings.md` had deferred.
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

### Three script modes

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
