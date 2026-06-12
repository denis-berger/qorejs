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

**Out**: sandboxing, plugin/dlopen-based modules, JIT tuning, npm interop,
TypeScript, `QQmlApplicationEngine` (deliberate — keep startup minimal, no
QtQuick).

## Architecture decisions (fixed)

- **Language**: C++20.
- **Build**: CMake >= 3.21.
- **Qt**: 6.5+ (`Core` + `Qml` + `Network` + `DBus` + `Sql`). NOT `QtQuick`.
  Developed against 6.8 — V4 quirks below were observed on that build.
- **License**: MIT.
- **Engine**: `QQmlEngine` (NOT `QJSEngine` — for free `Qt` namespace,
  `qmlRegisterType` for declarative types, property bindings; NOT
  `QQmlApplicationEngine` — too heavy, pulls QtQuick assumptions).
- **Class exposure**: `engine.globalObject().setProperty("QFoo",
  engine.newQMetaObject(&JsFoo::staticMetaObject))` for every exposed Qt
  class. Wrappers add `Q_INVOKABLE` constructors that stock Qt classes
  lack. One wrapper per pair of files under `src/qt_bindings/`.
- **TUI is a standalone QML module.** The `src/tui/` widget set is built by
  `qt_add_qml_module` (CMakeLists.txt) into a self-contained, dynamically
  loadable `Tui` plugin (`build/qml/Tui/`), installed to the Qt QML import
  path. Types use declarative `QML_ELEMENT`/`QML_NAMED_ELEMENT` macros (not
  imperative `qmlRegisterType`). It has ZERO dependency on qorejs core, so ANY
  QML host (`qml`, `qmlscene`, qorejs) can `import Tui 1.0`. qorejs is just a
  host: it adds `<exe-dir>/qml` (and Qt's standard `$QML_IMPORT_PATH`) to the
  engine's import path and imports the plugin like everyone else — it does NOT
  link it.
  `qoreml` (`src/qoreml_main.cpp`) is the minimal sibling host: a bare
  `QCoreApplication` + `QQmlEngine` runner linking only `Core`+`Qml` (no
  QtGui/QtQuick, no system bindings, no JS globals) — the leanest way to run a
  `Tui` (or any non-QtQuick) `.qml`. Same engine as qorejs, minus the batteries.
  Caveat: the stock `qml`/`qmlscene` tools link QtGui; on a headless box set
  `QT_QPA_PLATFORM=offscreen`, and prefer `qml` over `qmlscene` (the latter
  forces a window, unsuitable for a terminal root).
- **Declarative Qt bindings** (async-lifecycle: Process, TcpSocket, TcpServer,
  etc.) are qorejs-specific, so they live in a separate `Qore` URI registered by
  qorejs (`src/qt_bindings/register_qml_bindings.cpp`), NOT in the host-agnostic
  `Tui` module. They are dual-exposed: `new QTcpSocket()` in JS (via
  `register_all.cpp`), `TcpSocket {}` in QML after `import Qore 1.0` (Q-dropped
  names, like QtQuick's `Rectangle` not `QRectangle`).
- **Event loop**: `QCoreApplication::exec()` always runs. Scripts exit via
  explicit `exit(code)`, or auto-quit when top-level finishes AND
  `EventTracker`'s async refcount is zero. Each binding wrapper increments
  the tracker while a signal-promise or long-running op is pending.
- **Error model**: argument validation in wrappers calls
  `engine.throwError(QJSValue::TypeError, msg)`. Top-level uncaught
  exceptions print stack to stderr and exit 1.
- **Module loader**: CommonJS `require(path)`. Resolution: relative to
  caller, then `QOREJS_PATH` (colon-separated), then `/usr/lib/qorejs/js`.
  `.js` and `.json` only. Cache by realpath.
- **Binary data**: `QByteArray` auto-converts to JS `ArrayBuffer`.
  `ArrayBuffer.prototype.toString()` is overridden by V4 to return UTF-8.
  Writing accepts `ArrayBuffer` (auto-converts back to `QByteArray`).

## Three script modes

```
qorejs <script.js> [script-args...]   # JS mode: evaluate script in engine
qorejs <script.qml> [script-args...]  # QML mode: QQmlComponent load + run
qorejs <script.mjs> [script-args...]  # ESM mode: engine.importModule()
qorejs -e '<code>'                    # eval one-liner (JS)
qorejs --version / --help
```

All modes share the same engine instance and binding globals.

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

Registration lives in `register_all.cpp` (single source of truth).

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
```

`console`, `Qt.*`, property bindings: from QQmlEngine (do not duplicate).

## Conventions

- **C++ style**: 4-space indent, Qt naming (`camelCaseMethods`, `m_`).
  No exceptions — surface failures via `engine.throwError` or rejected promises.
- **Wrappers stay thin**: `Q_INVOKABLE` constructors + re-exposure of
  non-invokable methods. Wrapper > ~30 lines means something is off.
- **One Qt class per pair of files** under `src/qt_bindings/`.
- **`register_all.cpp` is the single source of truth** for what's exposed.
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

Buildroot: `buildroot/package/qorejs/` uses `cmake-package` infra.

## Git & releases

- **Commit on `master`** (no feature branch), but **always ask before
  committing** — finishing a feature is not an implicit request to commit.
- **Omit the `Co-Authored-By` trailer** from commit messages and PR bodies.
- **Binary version: single source of truth is `CMakeLists.txt`
  `project(... VERSION x.y.z)`**, injected as `QOREJS_VERSION`/`QOREML_VERSION`.
  Never hardcode a version string. Release checklist: (1) bump CMake `VERSION`;
  (2) update `buildroot/package/qorejs/qorejs.mk` `QOREJS_VERSION` (manual —
  Buildroot can't read CMake); (3) flip the Roadmap entry and add the next
  `(in progress)` entry; (4) `git tag vX.Y <commit>` (lightweight).

## Testing

`tests/run_tests.sh` iterates `test_*.{js,qml,sh}`, runs each via
`./build/qorejs`, expects exit 0. Supports a `// args: ...` directive.

`lib/test.js` — CommonJS test framework (`ok`/`equal`/`notEqual`/
`deepEqual`/`throws`/`match`/`run`/`summary`). Synchronous only.

`tests/test_examples.js` — runs all examples as subprocesses via QProcess.

## V4 quirks worth knowing before adding bindings

These cost real time to discover; reading them first saves a build cycle
per quirk.

1. **Inherited `Q_ENUM`s don't propagate through `newQMetaObject()`.**
   MIRROR the enum on the wrapper with a fresh `Q_ENUM` and pass-through
   values. See `js_io_device.h` and `js_process.h`.

2. **V4 in Qt 6.8 does NOT accept `async`/`await` syntax.** Use
   `.then()` chains. Promise itself works fine.

3. **JS signal handlers receive only the FIRST argument** of a multi-arg
   Qt signal. Read other fields from the QObject itself.

4. **`signalToPromise` releases its tracker via `inner.then(release)`,
   not inside the signal handler.** V4 doesn't drain microtasks before
   the next Qt event. Don't undo this in `src/promise.cpp`.

5. **Auto-quit uses a 5 ms `QTimer::singleShot`, not 0 ms.** A zero-shot
   fires between `.then` steps and kills promise chains. Don't drop the
   delay. See `src/event_tracker.cpp::maybeQuit`.

6. **`exit()` is sticky.** First call wins. See `src/exit.cpp`.

7. **`QCoreApplication::exit()` is a no-op if the event loop isn't
   running yet.** Our `exit()` defers via `QTimer::singleShot(0, ...)`.

8. **`console.log` goes to stderr by default in Qt.** We install a
   message handler in `main.cpp` routing debug/info to stdout, warn/error
   to stderr.

9. **`globalThis.X = ...` inside `engine.evaluate()` does NOT mutate the
   engine's global object in QQmlEngine.** Use
   `engine.globalObject().setProperty(...)`.

10. **`QStringList` from `Q_INVOKABLE` is NOT a standard JS Array.**
    `Array.isArray()` returns `false`. Check `.length` instead.

11. **V4 can't resolve same-name overloads differing only by extra params.**
    Different-arity overloads work. Same-name + extra param: V4 always
    calls the shorter one. Give them different names (e.g. `format(fmt)`
    instead of `toString(fmt)`).

12. **V4 can't pass wrapper objects as typed C++ reference parameters.**
    `const JsFoo&` won't convert. Use `QObject*`, `QString`, or primitives.

13. **Q_PROPERTY shadows same-name Q_INVOKABLE methods.** Use one or the
    other, never both for the same name.

14. **`QFile::atEnd()` returns `true` immediately on `/proc` files.**
    Use `readLine()` loop with length check instead of `while (!atEnd())`.

15. **`QTimer::start()` with no arguments is a separate overload.** V4
    requires both the `(int)` and `()` forms explicitly.

16. **V4 only exposes slots and Q_PROPERTY on raw `QObject*` from
    `Q_INVOKABLE` — regular public methods are invisible.** Create a thin
    wrapper re-exposing as `Q_INVOKABLE` (see `JsNetworkReplyWrapper`).

17. **Uncaught exceptions inside `.then()` callbacks are silently
    swallowed by V4.** The promise rejects but V4 never reports it. Always
    verify `.then()` chains complete via explicit `exit(0)`.

18. **`QDBusArgument::operator>>(QVariant&)` only works for D-Bus variant
    type ('v').** For plain elements use typed `operator>>`. See
    `convertDbusArgument()` in `js_dbus_interface.cpp`.

19. **Don't subclass `QDBusInterface` — its dynamic meta-object crashes V4.**
    Use composition. See `js_dbus_interface.h`.

20. **Inherited slots from QObject base classes are not always surfaced
    through `newQMetaObject()`.** Re-expose as `Q_INVOKABLE` forwarders.

21. **`Q_ENUM`s on singletons registered via `newQObject()` are not
    auto-surfaced.** Use `copyEnumsToJsValue()` from `register_all.cpp`.

22. **Bindings that retain `EventTracker` must store the pointer as
    `thread_local`** (Worker threads run their own engine + tracker).

23. **`QJSEngine::importModule()` is the only way to run ES module code.**
    `engine.evaluate()` rejects `import`/`export` as syntax errors.
    Errors come back as a value (`ns.isError()`), not thrown.

24. **Worker thread's `QQmlEngine` must be constructed inside the thread's
    started-lambda, not moved via `moveToThread()`.** V4 ties handles to
    the constructing thread.

25. **`Worker::terminate()` must NOT chain `finished -> deleteLater`.**
    Races with dispatch and segfaults. See `JsWorker::terminate()`.

26. **Cross-thread Worker messages are JSON-serialized via the engine's
    `JSON.stringify`/`JSON.parse`.** Non-serializable payloads raise
    TypeError from `postMessage`.

27. **TuiItem's default property is `data`, not `children`.** It routes
    `TuiItem*` to `children` (visual tree) and other `QObject*` to
    `resources`. This allows non-visual QtQml elements (`Timer`,
    `Binding`, `Connections`) and registered Qt bindings (`Process`,
    `TcpSocket`, etc.) to be placed directly inside `Screen { ... }`.

28. **`eng->throwError()` during `componentComplete()` leaves a pending
    JS exception that blocks V4 timer/signal dispatch.** Use `qWarning()`
    for non-fatal Screen init failures (non-TTY stdout, etc.) instead of
    `throwError()`. Only `throwError()` for genuine programmer errors
    (double Screen, wrong thread).

29. **Multiple `Binding {}` elements on the same property is unsupported
    by the QML engine** (not V4-specific — `qmllint` flags it as
    "duplicate bindings"). Use property expressions for multi-state.
    Single-condition `Binding` works correctly.

30. **Property bindings fire during QML component creation, before
    `componentComplete()`.** `TuiScreen::scheduleRender()` guards with
    `m_renderPending` in the `singleShot` callback so a direct
    `doRender()` in `componentComplete()` cancels the spurious
    scheduled render. Without the guard, the scheduled render overwrites
    `m_lastOutput` with a no-op diff frame.

## SQLite-specific behavior

- QSQLITE returns DATETIME columns as strings, not `QDateTime`. Scripts
  should `new Date(str)` or store epoch ints.
- Duplicate column names in `q.record()` collapse to the last value.
- `q.size()` is `-1` for SQLite SELECTs; use `numRowsAffected()` for writes.
- `lastInsertId()` truncates silently above 2^53.
- `close()` calls `removeDatabase()` — irreversible.

## Roadmap

- **v0.1-v0.6**: Complete. See git history.
- **v0.7**: TUI module (milestones 1–11). `Screen`, cell buffer + ANSI
  emitter, `Item`/`Label`, Yoga flexbox (`Hbox`/`Vbox`/`Grid` + attached
  layout props `Tui.fillWidth/preferred*/min*/max*/alignSelf/flexGrow/
  flexShrink/margins`), `Input`/`Button`/focus, diff-based rendering
  (`Screen.diffEnabled`, `Tui.Render.cellAt/renderDiff`,
  `lastOutputString()`), SIGWINCH resize (`Screen.columns/rows`, `resized`).
  Widgets: `List`, `Progress`, `Spinner`, `Table`, `ScrollView`, `Canvas`,
  `TextEdit`, `Repeater`. `InlineRegion` (non-fullscreen root sharing
  `TuiScreenBase`, scrollback `log()`, console redirect). Qt async bindings
  (Process/TcpSocket/TcpServer/UdpSocket/FileSystemWatcher/
  NetworkAccessManager/DBusInterface) for declarative QML. `clipsChildren`
  + `CellBuffer::blit()` clipping infra; `acceptsTab` virtual.
- **v0.8**: TUI polish. `Stack`, `Checkbox`, `TuiItem` border props
  (`border`/`borderTitle`/`borderFg`/`borderBg`). Mouse support modeled on
  QtQuick `MouseArea` (`mouseEnabled`, `Screen.mouseEnabled` SGR tracking,
  `pressed`/`released`/`positionChanged`/`wheel` carrying `TuiMouseEvent`,
  implicit grab, accept/bubble, click-to-focus; widget-level handlers on
  Button/Checkbox/List/Table/ScrollView/Input/TextEdit). `overwriteMode` on
  text widgets. Real hardware terminal cursor via CUP+DECSCUSR
  (`TuiItem::cursorInfo`, `Screen.hardwareCursor`). Arrow-key directional
  focus navigation (`keyEvent` returns bool, bubble to `TuiScreenBase`,
  Yoga-geometry nearest-neighbour, viewport-clipped).
- **v0.9**: app-wide mouse policy. `Screen.mouseMode` enum
  (`Explicit`/`Implicit`/`None`, default `None`) replaces
  `Screen.mouseEnabled`; tri-state `TuiItem::mouseEnabled`
  (`inherit`/`on`/`off`) resolved by `effectiveMouseEnabled()` (cascading).
  Standalone-module extraction: `src/tui/` became a self-contained
  dynamically-loadable `Tui` QML plugin (`qt_add_qml_module`, `QML_ELEMENT`,
  zero qorejs-core dep); qorejs is just a host adding `<exe-dir>/qml` to the
  import path; `qoreml` minimal sibling host; async bindings moved to the
  qorejs-owned `Qore` URI. (TUI milestones 1–13 complete.)
- **v0.10**: floating overlays. `Popup` (absolute-positioned `TuiItem`,
  centered + painted last via the screen overlay pass; `open`/`modal`/
  `closeOnEscape`/`closeOnClickOutside`/`dim`; z-ordered overlay stack with
  saved focus + scoped traversal on `TuiScreenBase`; fullscreen-only).
  Experiment: pure-QML widgets on a minimal C++ core — `Paintable` primitive
  (`paintRequested(TuiPainter*)`, content measure func, flex props) +
  C++-free `TuiQml` module reimplementing Label/Hbox/Vbox/Button in QML at
  behavioral parity.
- **v0.11**: theming / skins — see `plans/done/tui-themes-styles.md`. Painter
  merge: `TuiPainter` + `paintRequested` + `beginPaint(buf)` lifted into
  `TuiItem` so every item is uniformly drawable; all C++ widget `paint()`s
  rolled onto it. `Theme` (instantiable `QObject`, 7 color `Role`s
  Base/Accent/Focus/Selection/Header/Muted/Border + built-in palettes
  dark/light/nord/dracula/gruvbox/catppuccin; cascading `roleStyle`
  resolver, `inherit` flag). Glyph layer: 5 presets (border/button/toggle/
  scrollbar/marker) + tri-state `unicode` ASCII fallback. `Paintable` folded
  into `Item` (measure + flex props down to base; `tui_paintable.*` deleted).
  All visual widgets exist as both QML (default skin) and C++ (perf skin)
  twins, theme-aware. `Skin` object (instantiable `QObject`, widget-name →
  `Component` map, `base:` inheritance, `resolveSkin()` tree-walk;
  `DefaultSkin.qml` in `TuiQml`). **Model B skinning** (final): the authored
  widget is the one canonical object (state/bindings/handlers never
  replaced); skinning swaps only its appearance (paint+measure) via an
  internal child reading the host — also makes widgets composable
  (`Button { Spinner {} }`). Incremental rollout across all 9 visual widgets:
  fast path (no skin/no children) keeps inline `paint()`; delegate path
  engages on skin-or-children, driven by `skinRoleName()` +
  `createDefaultAppearance()` virtuals on the base. `GpioChip`/`GpioLine`
  bindings + `libgpiod` dependency removed. User docs:
  `docs/tui/11-theming.md`, `docs/tui/12-skins.md`. Sub-cell precision:
  Progress fills at eighth-of-a-cell granularity (left blocks `▏▎▍▌▋▊▉`), the
  ScrollView thumb is proportional + half-cell-positioned (`▀▄█`); auto-on when
  unicode, whole-cell fallback otherwise. Synthetic cursor for text widgets
  inside clipping viewports: `TuiPainter::modifyAttrs()` OR-merges attrs
  preserving char/fg/bg; both C++ and QML Input/TextEdit paint a fallback
  cursor when `hardwareCursorActive()` is false.
- **v0.12 (in progress)**: remote QML/TUI — see `plans/tui-remote.md`
  (design exploration; "the import is the seam" — one QML document runs local,
  `--serve` (state only), or `--remote-ui` (renders against a remote device)).
  Nothing implemented yet.
