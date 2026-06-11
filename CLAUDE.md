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
  `plans/` = design notes; `CLAUDE.md` = roadmap/architecture record.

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
- **v0.7**: TUI module — see `plans/tui.md`.
  Milestones 1-9 complete (Screen, cell buffer + ANSI emitter, Item + Label,
  Yoga flexbox layout with Hbox/Vbox/attached properties, Input + Focus,
  Button + Input widgets, diff-based rendering). Milestone 8 complete:
  `List` (single-select string list with keyboard navigation, scrolling,
  `model`/`currentIndex`/`currentItem`/`prefix`/`accepted` signal) and
  `Progress` (horizontal bar, `value` 0–1, `filledChar`/`emptyChar`,
  `showPercent`). Diff-based rendering: `emitDiff` compares old/new cell
  buffers, emits only changed cells; `Screen.diffEnabled` property, on
  by default; falls back to full redraw on dimension mismatch.
  `Tui.Render.cellAt()` for cell introspection,
  `Tui.Render.renderDiff()` for JS-level diff output.
  `Screen.lastOutputString()` exposes the last emitted ANSI frame.
  Milestone 9: SIGWINCH resize via self-pipe → `scheduleRender()`;
  `Screen.columns`/`Screen.rows` read-only properties, `resized` signal;
  full redraw forced on dimension change.
  `Repeater` type for dynamic delegates. `data`
  default property accepts non-visual QObjects. Attached properties:
  `Tui.fillWidth/Height`, `Tui.preferredWidth/Height`,
  `Tui.minimumWidth/Height`, `Tui.maximumWidth/Height`,
  `Tui.alignSelf` (string: `"center"`, `"flex-start"`, `"flex-end"`,
  `"stretch"`, `"baseline"`, `"auto"`), `Tui.flexGrow`, `Tui.flexShrink`,
  `Tui.margins`, `Tui.leftMargin/topMargin/rightMargin/bottomMargin`.
  Qt async bindings (Process, TcpSocket, TcpServer, UdpSocket,
  FileSystemWatcher, NetworkAccessManager, DBusInterface)
  registered for declarative QML use.
  Milestone 10: `InlineRegion` — non-fullscreen inline TUI root.
  `TuiScreenBase` base class shared with `Screen` (focus, key dispatch,
  Yoga layout, paint, stdin, SIGWINCH). `InlineRegion` owns bottom N
  rows of the primary screen (`regionHeight` property), no alt-screen.
  `log(text)` slot scrolls lines into native scrollback above the live
  region. `console.log`/`warn`/`error` auto-redirected through `log()`
  (with styled prefix for warn/error). `clearOnExit` property (default
  false). `RawMode` parameterized for alt-screen vs inline. ANSI emitter
  `startRow` parameter for region-relative addressing. `logged` signal.
  Milestone 11: extended widget set + clipping infrastructure.
  `Spinner` (animated indicator, 4 styles: dots/line/box/star,
  `running`/`style`/`interval`/`fg`/`bg`).
  `Table` (multi-column data display, `columns` list of
  `{header,width,key}`, `model` list of maps, `currentIndex`,
  scroll, keyboard nav, `accepted` signal, header/selected colors).
  `Grid` layout (Yoga flex-wrap, `columns` int, items flow
  left-to-right wrapping; `spacing`/`padding`).
  `ScrollView` (scrollable container with private `CellBuffer`,
  `contentWidth`/`contentHeight`/`scrollX`/`scrollY`,
  `showScrollBar`, keyboard scroll). `Canvas` (isolated render
  region for TUI-in-TUI, `clipsChildren`, `drawText`/`drawCell`/
  `clear` for programmatic drawing plus declarative children).
  Infrastructure: `CellBuffer::blit()` for rectangular copy with
  wide-char edge handling; `TuiItem::clipsChildren()` virtual
  checked by `paintTree()`; `applyLayoutResults()` and
  `insertChild()` made virtual; layout members moved to protected.
  `TuiItem::acceptsTab()` virtual (default false); when true, Tab
  is delivered to the focused widget instead of triggering focus
  navigation. `TextEdit` (multi-line editor, `text`/`lineCount`/
  `cursorRow`/`cursorCol`/`readOnly`/`overwriteMode`/`fg`/`bg`, Yoga
  measure func, vertical scroll, Tab inserts 4 spaces, acceptsTab true).
  Live editor example (`examples/tui/live-editor/`): split-screen
  QML editor + Canvas preview via `Qt.createQmlObject`, 400ms
  debounce, Ctrl+S save, file load via `argv[1]`.
- **v0.8**: TUI polish. `Stack` (content switcher, `currentIndex`/`count`).
  `Checkbox` (toggle, `text`/`checked`/`toggled` signal; toggles on both
  Space/Enter and mouse press, emitting `toggled` either way). Border properties
  on `TuiItem`: `border`, `borderTitle`, `borderFg`, `borderBg` —
  box-drawing chars with optional centered title, Yoga padding of 1 cell.
  Mouse support modeled on QtQuick `MouseArea`: `mouseEnabled` on `TuiItem`
  opts an item into hit-testing; `Screen.mouseEnabled` additionally enables
  SGR extended mouse tracking (`ESC[?1002h` + `ESC[?1006h`). Separate
  signals per action: `pressed`/`released`/`positionChanged`/`wheel`, each
  carrying a `TuiMouseEvent` (`button`, `x`, `y`, `modifiers`, `wheelDelta`,
  `accepted`). Dispatcher picks the deepest `mouseEnabled` target; on
  press, sets implicit grab and routes subsequent move/release to grabber
  until release. `ev.accepted` defaults to true (consume); handlers set it
  to false to bubble to the next `mouseEnabled` ancestor (Qt-style). Press
  also click-to-focuses the accepting item if focusable (independent of
  whether the widget overrides `mousePressEvent`). `MouseAction`
  enum + `MouseEvent` struct in `key.h` are internal SGR-parser types.
  Widget-level mouse handlers (override `mousePressEvent`/`wheelEvent`):
  `Button` (press→`clicked`), `Checkbox` (press→toggle), `List` and
  `Table` (press→select row, wheel→scroll; Table offsets for its header
  row), `ScrollView` (wheel→scroll), `Input` and `TextEdit`
  (press→position cursor at the clicked cell; TextEdit is wide-char aware
  and wheel-scrolls by moving the cursor).
  `Input` and `TextEdit` have an `overwriteMode` property (mirrors Qt's
  `QTextEdit.overwriteMode`): the `Insert` key toggles it; typed chars
  replace the char under the cursor (up to line end) instead of shifting.
  Real hardware cursor: the focused text widget drives the actual terminal
  cursor via CUP + DECSCUSR (`ESC[ q`) appended to each frame —
  blinking bar (`ESC[5 q`) for insert, blinking block (`ESC[1 q`) for
  overwrite (native blink, zero CPU). `TuiItem::cursorInfo(col,row,shape)`
  virtual (default false) reports the 0-based buffer cell + DECSCUSR code;
  `TuiScreenBase::appendCursorSequence()` emits CUP+shape+`?25h` when the
  focused item reports a cursor, else `?25l` (hidden — non-text focus, no
  focus, or scrolled out of view). `Screen.hardwareCursor` (default true)
  disables it. `TuiItem::hardwareCursorActive()` (screen reachable +
  `hardwareCursor` on + no `clipsChildren` ancestor) is the single switch:
  text widgets paint their synthetic cursor cell (`AttrUnderline`/
  `AttrReverse`) only when it's false. Virtual surfaces (`ScrollView`,
  `Canvas`) render children into a buffer-local space, so descendants there
  keep the painted cell, not the hardware cursor. `RawMode` restore resets
  the shape (`ESC[0 q`) so exit/crash doesn't leak a cursor shape.
  Arrow-key directional focus navigation (Qt `StrongFocus` / Textual
  model): `TuiItem::keyEvent` returns `bool` (true = consumed). The
  focused widget gets the key first, then it bubbles up the parent
  chain; if it reaches `TuiScreenBase` unhandled AND is an unmodified
  arrow, `focusInDirection()` moves focus to the nearest focusable
  neighbour by Yoga geometry (half-plane filter → perpendicular-overlap
  preference → nearest-edge distance → tree order; no wrap-around).
  Widgets that consume arrows (Input, TextEdit, List, Table, ScrollView)
  own them fully — focus does not escape at a boundary; Tab leaves them.
  Lives on `TuiScreenBase` so `Screen` and `InlineRegion` share it.
  Example: `examples/tui/tui-arrow-nav.qml`. Viewport clipping: directional
  navigation maps each focusable item into absolute screen space through its
  clipping ancestors (`TuiItem::contentScrollX/Y()` report a container's
  scroll offset) and skips any item clipped out of a `ScrollView`/`Canvas`
  viewport — `itemScreenRects()` in `tui_screen_base.cpp` returns the
  visible (clipped) rect, false when fully hidden. Test:
  `tests/tui/test_tui_arrow_scroll_clip.sh`.
- **v0.9**: app-wide mouse policy + hierarchical
  participation. `Screen.mouseMode` enum (`Explicit`/`Implicit`/`None`,
  default `None`) replaces `Screen.mouseEnabled` as the terminal-tracking
  switch — tracking is now *coupled* to the mode (SGR `?1002h`/`?1006h`
  on for `Explicit`/`Implicit`, off for `None`). Default `None` preserves
  the old "no mouse unless asked" behavior (apps that don't opt in never
  grab the mouse / lose native selection). `TuiItem::mouseEnabled` is now
  **tri-state** (`QVariant`: `"inherit"` (default) / `"on"` / `"off"`,
  with bool `true`/`false` accepted as `"on"`/`"off"` aliases).
  `effectiveMouseEnabled()` resolves participation: an `"off"` item or any
  `"off"` ancestor disables the whole subtree (cascades, like Qt's
  `enabled`); an explicit `"on"` participates regardless of mode but does
  NOT propagate down to `"inherit"` descendants (so an unmarked `Label`
  inside an enabled container stays click-through); `"inherit"` defers to
  `mouseMode` (`Implicit` ⇒ participate, `Explicit`/`None` ⇒ not). The
  dispatcher/hit-test (`itemAt`, bubble loop, screen fall-through) all use
  `effectiveMouseEnabled()` instead of the raw flag. `findScreen()` only
  walks ancestors, so `effectiveMouseEnabled()` self-checks
  `qobject_cast<TuiScreenBase*>(this)` for the root. Migration: a Screen
  that set `mouseEnabled: true` now sets `mouseMode: Screen.Explicit`
  (keep per-widget `mouseEnabled: true`) or `Screen.Implicit` (drop them).
  Examples: `examples/tui/tui-mouse.qml` (explicit), `examples/tui/tui-gallery.qml`
  (implicit). Tests: `tests/tui/test_tui_mouse_mode.sh`.
  Standalone-module extraction (closes out the TUI line): the `src/tui/`
  widget set became a self-contained, dynamically loadable `Tui` QML
  plugin (`qt_add_qml_module`, declarative `QML_ELEMENT` macros, zero
  qorejs-core dependency) importable by ANY QML host. qorejs is now just a
  host that adds `<exe-dir>/qml` + `$QOREJS_QML_PATH` to the import path
  and `import Tui 1.0` like everyone else; `qoreml` (`src/qoreml_main.cpp`)
  is the minimal `Core`+`Qml`-only sibling host. Async/lifecycle bindings
  (Process, TcpSocket, …) moved out of `Tui` into the qorejs-owned `Qore`
  URI. See the "Architecture decisions" + "Design principle" sections
  above for the full shape. Examples/tests relocated under
  `examples/tui/` and `tests/tui/`. Follow-up fixes: ScrollView viewport
  sizing (decouple content from flex layout), `Screen.columns/rows`
  binding (was frozen at 0 until first resize), viewport-clipped focus
  navigation, test-runner stdin drain. Version bumped to `0.9.0`
  (`CMakeLists.txt`, `src/main.cpp`, Buildroot package). All
  milestones 1–13 (`plans/tui.md`) complete; full test suite green.
- **v0.10**: floating overlays / modal dialogs. `Popup`
  (`src/tui/tui_popup.{cpp,h}`, QML `Popup`) — a `TuiItem` declared
  inside a `Screen` that stays out of its parent's flex flow
  (`YGPositionTypeAbsolute`) and, while `open`, is centered in the
  terminal and painted last by the screen's overlay pass. Properties:
  `open`, `modal` (default true), `closeOnEscape` (default true),
  `closeOnClickOutside` (default false), `dim` (default true); signals
  `opened`/`closed`; methods `close()`/`toggle()`. Mechanics, all on the
  shared `TuiScreenBase`: an `isOverlay()` virtual (default false; `Popup`
  true) makes `paintTree()` skip overlay children so `paintOverlays()`
  can draw them on top — optional background `applyDim()`, an opaque
  per-overlay panel fill, then the subtree. `addOverlay`/`removeOverlay`
  keep a z-ordered stack with saved focus: opening saves the current
  focus and moves it into the popup, closing restores it. Focus traversal
  (`focusNext`/`focusPrevious`/`focusInDirection`) is scoped to
  `activeScopeRoot()` (topmost overlay or the screen). When modal,
  `topModalOverlay()` confines mouse hit-testing to the popup and swallows
  background clicks (optionally closing on outside click); `Escape` closes
  the topmost `closeOnEscape` popup before any widget sees it. Centering
  uses `TuiItem::translateSubtree()` after layout. Overlays require a
  fullscreen `Screen` — `InlineRegion::overlaysSupported()` returns false
  and `Popup` warns + stays closed there. Incidental fix: explicit
  width/height are now stored separately (`m_explicitWidthValue/Height`)
  so a `display:none` (closed) render no longer zeroes them; a
  declaratively-set `border` now reserves its 1-cell padding at
  `componentComplete` (so a borderless-padding `Popup` insets content).
  Example: `examples/tui/tui-popup.qml`. Tests:
  `tests/tui/test_tui_popup.sh` (open/close/focus-scope, inspect-based),
  `tests/tui/test_tui_popup_escape.sh` (PTY: Escape closes a modal popup).
  Experiment — pure-QML widgets on a minimal C++ core. Probes "how much of
  the widget layer can leave C++". `Paintable`
  (`src/tui/tui_paintable.{cpp,h}`, QML `Paintable`) is a lean `TuiItem` that
  is the single primitive enabling QML-authored widgets: it emits
  `paintRequested(TuiPainter* p)` so a leaf draws imperatively (`p.text/cell/
  fill/width/height`, item-local + auto-clipped to the rect — the lightweight
  cousin of `Canvas`); exposes `contentWidth`/`contentHeight` feeding a Yoga
  measure func so text leaves self-size (a node may have a measure func XOR
  children, so it is installed only for a sized leaf and dropped once children
  appear); and exposes flex props (`flexDirection`/`spacing`/`padding`/
  `justifyContent`/`alignItems`) so it doubles as a layout container. Two
  supporting C++ additions: `Tui.Render.textWidth(s)` (wcwidth column count,
  for QML self-measuring) and `TuiItem::acceptKey()` — the declarative
  equivalent of `keyEvent()` returning true: a `keyPressed` handler calls it to
  consume the key (base `keyEvent` now returns the flag, default false, so all
  C++ widgets are unchanged). A second, C++-free QML module `TuiQml`
  (`src/tui_qml/*.qml`, `qt_add_qml_module` with `QML_FILES`, `URI TuiQml`,
  zero link to `tui_module`) reimplements `Label`/`Hbox`/`Vbox`/`Button`
  purely in QML on top of `Paintable` — at full behavioral parity with the C++
  versions (render, Tab/arrow focus nav, mouse click, key-consume). It imports
  `Tui` like any host; both modules resolve via the same `<exe-dir>/qml` import
  path. Example: `examples/tui/tui-qml-widgets.qml` (note `mouseMode:
  Screen.Implicit` + per-button `focus: true` — the toolkit's opt-in
  conventions for mouse and tab order). Tests: `tests/tui/test_tui_qml_widgets.sh`
  (QML Label cells === C++ Label cells), `_nav.sh` (Tab + arrow), `_mouse.sh`
  (SGR click → `clicked`), `_consume.sh` (Enter consumed, no bubble). Remaining
  C++-only capabilities not yet surfaced to QML (the gap to a *full* widget
  port): scroll/clip viewports, the hardware text cursor (`cursorInfo`).
- **v0.11**: theming / skins — see `plans/tui-themes-styles.md`
  (layered Theme palette / swappable Skin impls / Painter-into-`TuiItem`
  model). **Tier-1 (the enabling merge) — DONE:** the `TuiPainter` draw
  surface, `paintRequested(TuiPainter*)` signal, and `beginPaint(buf)` helper
  were lifted from `Paintable` up into `TuiItem`, so every item is uniformly
  drawable; the base `paint()` retargets a shared painter and emits
  `paintRequested` (a QML subclass draws via `onPaintRequested`; a C++ subclass
  overrides `paint()` and draws through `beginPaint(buf)`). `TuiPainter` lives
  in `src/tui/tui_painter.{h,cpp}`; its API is `text(col,row,s,fg,bg,attrs)` /
  `cell(col,row,ch,fg,bg,attrs)` / `fill(ch,fg,bg,attrs)` / `width()` /
  `height()`, all item-local coords auto-offset to `x()/y()` and clipped to the
  item rect. Every C++ widget's `paint()` was rolled out onto it (Label first
  as the reference, then button/checkbox/input/progress/list/spinner/table/
  textedit; `scrollview` routes only its scrollbar thumb through the painter and
  keeps its private content buffer; `canvas` unchanged — own buffer, imperative
  `-1 → ColorDefault` contract preserved). Carve-outs: the synthetic text
  cursor (Input/TextEdit) stays a direct buffer read-modify-write the painter
  can't express; `table` gained a `clipToCells()` helper (mirrors `putString`'s
  codepoint handling: control → `'?'`, combining skipped) to replace
  `putString`'s per-column clip. This reframes the TuiQml experiment: the base
  is now paint-capable, so C++ and QML are co-equal ways to author a skin.
  **Tier 3 (Theme palette) — DONE** (the self-contained, paint-only color
  layer): `tui_style.h` holds the host-agnostic `tui::Role`
  (Base/Accent/Focus/Selection/Header/Muted/Border) + `Style` triple
  (`fg`/`bg` = `0xRRGGBB`, -1 = unset; `attrs` = `CellAttr` bitfield). `Theme`
  (`tui_theme.{h,cpp}`, QML `Theme`) is an instantiable non-visual `QObject`:
  one `QVariantMap` prop per role (assigned whole as a JS map — dodges the
  Q_GADGET quirk), a `name` pre-loading a built-in palette
  (`dark`/`light`/`nord`/`dracula`/`gruvbox`/`catppuccin`), an `inherit` flag,
  one `changed()` signal. `TuiItem` gained a `theme` property (connects
  `changed → scheduleRender`) and the resolver: `roleStyle(role)` walks
  self→ancestors filling still-unset fg/bg + OR-merging attrs, stopping at an
  `inherit:false` theme; `themed(role,fg,bg,attrs)` overlays explicit widget
  props; `focusStyle(s)` overlays the Focus role (fallback `AttrReverse`). Every
  widget `paint()` resolves its role(s) instead of raw `m_fg/m_bg`
  (Label/Button/Checkbox/Input/TextEdit/Spinner → Base; Progress →
  Accent+Muted; List/Table → Base+Selection+Focus, header → Header; ScrollView
  thumb → Muted; borders → Border). No-theme apps render identically to before.
  `Tui.Attr` singleton mirrors `tui::CellAttr` for QML (`Tui.Attr.Bold | …`).
  Example `examples/tui/tui-theme.qml` (live palette swap + scoped subtree).
  Test `tests/tui/test_tui_theme.sh`.
  **Glyph layer (Theme extension) — DONE** (the chrome-character sibling of the
  color palette): `tui::Glyph` (Border/Button/Toggle/Scrollbar/Marker) in
  `tui_style.h`; preset tables as pure functions in `tui_glyphs.{h,cpp}`
  (preset name + resolved `unicode` flag → chars, every preset width-preserving
  so a swap is repaint-only). `tui::BorderGlyphs` (6 box chars) moved to a
  top-level struct in `cell_buffer.h`; `CellBuffer::drawBorder` takes one
  (default single-line). `Theme` gained five preset string props
  (`borderStyle`/`buttonStyle`/`toggleStyle`/`scrollbarStyle`/`markerStyle`, ""
  = unset) + a tri-state `unicode` (`QVariant`: null = cascade then auto-detect
  from `$LANG`/`$LC_ALL`; false = ASCII fallback across all roles). `TuiItem`
  resolvers `glyphPreset(Glyph)`/`unicodeGlyphs()` cascade like `roleStyle`
  (`inherit:false` cuts off), plus `resolvedBorderGlyphs()`. Wired: border in
  `paintTree`, toggle in checkbox, delimiters in button, thumb in scrollview,
  marker in list (only when `prefix` not explicitly set; markers are 1-cell so
  layout is unchanged). No-glyph-theme renders identically to before. Example
  `examples/tui/tui-glyphs.qml`, test `tests/tui/test_tui_glyphs.sh`. Spinner
  frame sets + Progress `filledChar`/`emptyChar` stay per-instance (not glyph
  roles).
  **Tier-2 step 2 — fold `Paintable` → `Item` — DONE** (symmetric half of the
  Tier-1 paint merge: Tier-1 lifted *paint* into `TuiItem`, this lifts *measure
  + layout-props*). `contentWidth`/`contentHeight` + the self-measure Yoga func
  and the five flex props (`flexDirection`/`spacing`/`padding`/`justifyContent`/
  `alignItems`) moved from `TuiPaintable` down into `TuiItem`;
  `src/tui/tui_paintable.{h,cpp}` deleted. The single concrete QML widget base is
  now `Item` — `Item { property string text; onPaintRequested: … }` is the
  QtQuick mental model. Two guard flags keep unstyled items / existing C++
  widgets byte-identical: `updateMeasureFunc()` no-ops unless
  `m_usesContentMeasure` (set only when `contentWidth/Height ≥ 0`), so it never
  clears the measure funcs widgets install in their constructors;
  `applyFlexStyle()` runs in `componentComplete()` only if `m_flexConfigured`,
  and *before* the border-padding block so a bordered item's 1-cell ring still
  wins (the C++ `Hbox`/`Vbox`/`Grid` re-apply their own styles after base
  `componentComplete()`, unaffected). `src/tui_qml/{Label,Hbox,Vbox,Button}.qml`
  now subclass `Item`. Suite green; `ldd` clean. The rest of Tier 2 (Skins)
  remains design-only.
  **Tier-2 step 4 — theme-aware QML widgets + cursorInfo — DONE.** The C++
  theme resolvers were exposed to QML via 12 `Q_INVOKABLE` bridge methods on
  `TuiItem` (`resolveRole`/`resolveThemed`/`resolveFocus`/`resolveSecondary`/
  `resolveMuted` returning `{fg,bg,attrs}` maps; `resolvedButtonOpen/Close`/
  `resolvedToggleOn/Off`/`resolvedMarker`/`resolvedScrollbarThumb` for glyphs).
  All 7 visual QML widgets (`Label`/`Button`/`Checkbox`/`Progress`/`Spinner`/
  `List`/`Table`) now resolve theme roles and glyph presets instead of using
  raw `fg`/`bg` and hardcoded attrs — matching the C++ widget pattern exactly.
  No-theme apps render identically to before (resolvers return defaults).
  `cursorScreenCol`/`cursorScreenRow`/`cursorShape` Q_PROPERTY on `TuiItem`
  allow QML widgets to drive the hardware text cursor (the base `cursorInfo()`
  returns these when explicitly set). C++ widgets that override `cursorInfo()`
  are unaffected. Tests: `tests/tui/test_tui_qml_themed.sh` (QML widgets pick up
  theme colors), `tests/tui/test_tui_cursor_info.sh` (declarative cursor drives
  hardware cursor). `ldd` clean.
  **Tier-2 step 4 (cont.) — Input/TextEdit ported to QML — DONE.** The last two
  C++-only visual widgets now have pure-QML twins (`src/tui_qml/Input.qml`,
  `TextEdit.qml`) at render + behavior parity — every visual widget now exists
  in both QML (default skin) and C++ (perf skin). Two prerequisite primitives
  surfaced on `TuiItem` (the established "expose a C++-only mechanism to QML"
  pattern): a **settable `acceptsTab`** property (base `acceptsTab()` returns
  `m_acceptsTab`; the C++ `TextEdit` override → `true` still wins) so a QML
  `TextEdit` claims Tab; and the step-4 hardware-cursor props were **renamed
  `cursorCol`/`cursorRow` → `cursorScreenCol`/`cursorScreenRow`** (kept
  `cursorShape`) to free `cursorRow`/`cursorCol` for `TextEdit`'s text-caret API
  (line/column in characters, ≠ screen cells). The QML ports drive the real
  terminal cursor via the base props rather than a synthetic painted cell —
  so a QML text widget inside a `clipsChildren` viewport shows no cursor (the
  C++ synthetic-cursor buffer read-modify-write can't be expressed by the
  painter; out of scope). Example `examples/tui/tui-qml-text.qml`. Tests:
  `test_tui_qml_input.sh` (byte-identical `inspect()` rows vs C++ twins),
  `test_tui_qml_input_type.sh` (PTY: typing updates `text`, Enter fires
  `accepted()`, focused widget emits the DECSCUSR cursor). Suite green; `ldd`
  clean.
  **Tier-2 step 5 — the `Skin` object — DONE.** The keystone of the Skins tier:
  a first-class, runtime-resolvable `Skin` = a `widget-name → implementation-
  Component` map with `base:` skin-on-skin inheritance. Until now the QML
  default skin and the C++ perf skin were selectable only by which URI a
  document imported (`Tui` vs `TuiQml`); a `Skin` makes that choice an object
  both later resolvers consume. `TuiSkin` (`src/tui/tui_skin.{h,cpp}`, QML
  `Skin`) is an instantiable non-visual `QObject` modeled on `TuiTheme`: `name`,
  `base` (`TuiSkin*`), `components` (a `QVariantMap` assigned whole as a JS map —
  values are `QQmlComponent*`, since an inline `Component {}` *is* one), one
  `changed()` signal, and `Q_INVOKABLE QQmlComponent* resolve(name)` walking the
  `base` chain (self-reference guarded). `TuiItem` gained a `theme`-parallel
  `skin` property (`setSkin` connects `changed → scheduleRender`) and
  `Q_INVOKABLE resolveSkin(name)` — the shared lookup that walks self→ancestors
  for the nearest skinned item, then delegates to its `resolve()`; `nullptr`
  when no skin is in scope (so no-skin apps are untouched). The default skin
  instance is authored in QML in the `TuiQml` module
  (`src/tui_qml/DefaultSkin.qml`) to keep the dependency direction `TuiQml →
  Tui` — a `Skin` mapping all 12 widget names to `Component { <TuiQml widget> {}
  }` (sibling types, resolved implicitly; `Skin` qualified from `Tui` to dodge
  the C++ widget name clash). No swap mechanism ships here — instantiation /
  selection is steps 6 (per-document load-time resolver, the live-editor
  payoff) and 7 (per-subtree proxy), both consumers of `resolveSkin()`. The C++
  "perf skin" needs no artifact: bare `Tui.*` types, or a `Skin` pointing an
  entry at a `Component { <Tui widget> {} }`. Test `tests/tui/test_tui_skin.qml`
  (no PTY — pure resolution: mapped-component createObject identity, base-chain
  fallback, unmapped → null, tree-walk nearest-wins + no-skin → null, all 12
  default names resolve). Suite green; `ldd` clean on both modules.
  **Tier-2 steps 6–7 — Model B rollout — DONE.** Three spikes (full
  record in `plans/tui-themes-styles.md`) reshaped what a skin *is*:
  (1) the planned **load-time token-remap** (`Button {}` resolves to the skin's
  type at load) is **not buildable** without QtQuick's folder-of-QML +
  `QQmlFileSelector` ceremony — QML binds an element token to a *type* in a
  compile phase before any object exists, and the only hooks there (file
  selector / url interceptor / import path) resolve a name to a *file or C++
  type*, never to the step-5 `Skin`'s in-memory `Component`.
  (2) the **replacement** model (instantiate the skin Component, transplant the
  author's props/children, splice it in) works mechanically BUT **cannot be
  binding-faithful**: a classic QML binding's target object is baked in at
  creation (`QQmlAnyBinding::installOn` asserts `targetObject == target`), so a
  bound `text:` cannot move to the replacement object (it came back empty), and
  author `on<Signal>` handlers are lost too. ⇒ the authored object must stay
  canonical.
  (3) **Model B (decided): the authored widget is the ONE canonical object**
  (state + behavior + bindings + handlers, never replaced); skinning swaps only
  its **appearance (paint + measure)**, which lives in an internal child item
  that reads the host. This also makes widgets **composable**
  (`Button { Spinner {} }`): the measure-func-XOR-children Yoga rule is resolved
  the QtQuick way — intrinsic content becomes an internal child leaf, so a widget
  is a paint+container. (Trade-off vs the old design: a skin changes how a widget
  draws/sizes/arranges, NOT what sub-objects it is recomposed from.)
  **Rollout strategy: (i) incremental** — keep each C++ `paint()` as the default
  look and engage the appearance-delegate path only when a widget has children or
  a skin (childless no-skin widgets keep today's fast path), vs (ii) convergence
  (every default look becomes a QML delegate, retire C++ paint). Strategy (i)
  chosen.
  **Model B incremental rollout — ALL 9 visual widgets DONE (Label/Button/
  Checkbox/Progress/Spinner/List/Table/Input/TextEdit).** Each widget follows
  the same pattern: (a) **fast path** — no skin and no author children → inline
  `paint()` + widget's own Yoga measure func, zero overhead, byte-identical to
  pre-skin; (b) **delegate path** — skin in scope or author children → the host
  drops its measure func, becomes a `flexDirection: Row` container, and an
  internal appearance child is created at `componentComplete()`: the skin's QML
  Component (injected `host` context property via `beginCreate`) or the C++
  default (`TuiXxxAppearance` — a no-`Q_OBJECT` `TuiItem` subclass with its own
  measure func + paint reading `m_host`). The appearance child is marked
  `setInternal(true)` (hidden from the QML `children` list) and
  `setMouseEnabled("off")` (clicks fall through to the host).
  The per-widget orchestration lives ENTIRELY in the `TuiItem` base, driven by
  two virtuals a skinnable widget overrides: `skinRoleName()` (the Skin
  component key, "" = not skinnable) and `createDefaultAppearance()` (the C++
  default look). Base `componentComplete()` calls `appearanceWanted()` (skin
  resolves OR author children) → `engageContainerLayout()` (drop measure func +
  `flexDirection: Row`) before `syncYogaChildren()`, then `setupAppearance()` at
  the end (`instantiateSkinAppearance()` for the QML skin Component, else the C++
  default) → `markAppearanceDirty()` (guarded by `YGNodeHasMeasureFunc` since a
  flexGrow appearance like Input has none). A widget thus adds only its
  `*Appearance` class + the two one-line overrides; no per-widget
  `componentComplete`/`prepareComplete`/`engageAppearance`/`markAppearanceDirty`
  (the `prepareComplete()` virtual remains as an extra hook, default no-op).
  Infrastructure on `TuiItem`: `m_internal` flag, `authorChildCount()`/
  `authorChildAt()` (filtered accessors), `childCountCb`/`childAtCb` (QML list
  property callbacks) skip internals while C++ `childCount()`/`childAt()` remain
  unfiltered (engine needs the full tree).
  Tests: `tests/tui/test_tui_skin_modelb_spike.sh` (+ fixture
  `tests/tui/fixtures/spike_modelb_button.qml`) — binding-faithfulness (`text:`
  tracks live mutation), composability (author `Label` child beside chrome),
  skin-swap (`<<Hi>>` QML appearance reading `host`), internal-child hiding.
  `test_tui_skin_modelb_widgets.sh` — every one of the 9 widgets resolves a
  custom skin appearance (inspect-based). `test_tui_skin_modelb_compose.sh` —
  author-child composition + internal-child hiding across List/Table/Input/
  TextEdit. `test_tui_skin_modelb_cursor.sh` (PTY) — a skinned Input/TextEdit
  still drives the hardware cursor at the right cell and click-positions
  against the appearance child's geometry. Examples: `examples/tui/tui-skin.qml`
  (custom skin, screen-wide + scoped subtree), `examples/tui/tui-compose.qml`
  (`Button { Spinner {} }` composition). Full suite green; `ldd` clean.
  The `GpioChip`/`GpioLine` bindings and the `libgpiod` build dependency were
  removed (deprecated): no more `pkg_check_modules(LIBGPIOD ...)`, no
  `src/qt_bindings/js_gpio_*`, no `examples/gpio-*.js`.
  User docs: `docs/tui/11-theming.md` (color roles + glyph presets),
  `docs/tui/12-skins.md` (Model B skins). Backlog: sub-cell precision for
  Progress / scrollbar (`plans/tui-themes-styles.md`).
- **v0.12 (in progress)**: remote QML/TUI — see `plans/tui-remote.md`
  (design exploration; "the import is the seam" — one QML document runs local,
  `--serve` (state only), or `--remote-ui` (renders against a remote device)).
  Nothing implemented yet.
