# Tui — standalone QML module

`qt_add_qml_module`, plugin in `build/qml/Tui/`, declarative
`QML_ELEMENT`/`QML_NAMED_ELEMENT` (not `qmlRegisterType`). ANY QML host can
`import Tui`. Leanest runner: `qoreml`. Stock `qml` links QtGui: on a headless
box set `QT_QPA_PLATFORM=offscreen`; prefer `qml` over `qmlscene`.

Destroying a `Screen` restores the terminal and leaves `s_screens`, so a second
dialog can open.

## Rules

- **Keep Tui REPL-unaware**: hosts drive it off generic `Input` signals
  (`upPressed`/`downPressed`/`tabPressed` with `acceptsTab`) and the Screen's
  `keyPressed`. `keyEvent` takes `const tui::KeyEvent&` (`{key, modifiers,
  text}`); QML reads modifiers from `lastModifiers` + `Mod.*`.
- Dynamically created items need `TuiItem::adopt()` + `grantInitialFocus()`
  (`createObject(parent)` only sets the QObject parent). A host that has to hear what the
  item emits in `Component.onCompleted` makes it with `TuiScreenBase::createItem()`. Shared
  modal mechanics: `lib/modal-host.js`.
- **Scroll widgets sharing a bounded axis** use **axis-aware measure**
  (`tui::scrollMeasureSize` in `tui-item.h`: 0 on the flex-fill axis, natural
  clamped size on the other) — NOT dropping the measure func (reintroduces the
  0-size first frame). Tests: `tests/tui/test-tui-fill-share*.sh`.
- `quitOnInterrupt: false` for a host that stays after Ctrl-C (REPL, line CLI): else the screen
  on the controlling terminal ends the process after `interrupted`. A headless terminal does not
  show that, test it on a pty (`test-cli-ctrlc.sh`).
- A modal that `.connect`s to longer-lived senders must disconnect in
  `Component.onDestruction`; an `InlineRegion` root child needs
  `Tui.fillHeight`.
- Headless piloting: `QOREJS_TTY=buffer` + `Screen.ttySendInput`/`ttyResize`/
  `ttyCapturedOutput`.
- Styled text: `Label.spans`, `List.highlightRanges`, `Label.markup` (BBCode
  `[b][dim][i][u][rev][fg=#RRGGBB][/]`); spans apply under `wrap: true`.
- What the other end of a terminal says is not trusted: its size goes through
  `TuiTerminal::termSize()` (at most 1000 x 500), never `tty->size()`. A cell may
  hold any character; the emitter draws control characters as `?` (`appendGlyph`).
- Key numbers (`input/key.h`): a character is its code point, a named key Qt's number
  (above 0x10FFFF). Test for a character with `tui::isCharacter(key)`. Text positions
  step with `text-cursor.h`: an emoji is two UTF-16 units.
- Character width is `tui::charWidth()`, never `wcwidth()`: a target may have no locale
  files. What a text takes when drawn is `tui::textWidth()` (a control character is a `?`, one
  cell). What is painted over half a wide character is repaired in `present()`.
- A render that changes neither a cell nor the cursor sends nothing (`present()`): an animation
  on a hidden page must not wake up a remote client.
- Bytes to a terminal go through `tui::writeAll()` (`terminal/fd-write.h`): a `write()`
  may take a part. UTF-8 from outside goes through `Utf8Decoder`.
- `RawMode` takes only signals at `SIG_DFL`: a script's `onSignal` handler stays.
- Children change only through `insertChild()` and `unlinkChild()`: they keep `m_children`,
  `m_parentItem` and the Yoga tree the same. A Yoga node with a measure function and a
  child aborts the process (`prepareForChild()`).
- An object a script gives (`theme`, `skin`, a `Component`) is kept as `QPointer` plus
  `tui::holdForScript()` (`js-hold.h`), else the garbage collector takes it.
- Never `delete` an item where one of its handlers may run: Qt aborts. Unlink it, then
  `deleteLater()` (`TuiRepeater::retire()`).
- `Repeater`: rows that go are retired before one that stays gets its new data. What it has in
  common with the one of Wui is in `lib/keyed-list/`.
- A `DeviceTty` that is done with its peer calls `giveUp()`, never `closed()` itself.
- The message handler of an `InlineRegion` is installed once and stays
  (`captureMessages()`): taking it away would take those on top of it away too. `Log` below
  it gets the records through the `logRecordOnly` property of the application.
- What is written to a remote terminal before its handshake is lost: mode switches go out
  from `doRender()` too (`syncMouseTracking()`). During construction `tty()` may still be
  the terminal the host was started from: write nothing before `m_initDone`.
- A peer may start anew at any time (`TuiAnsiTty::restarted`, a page that was reloaded): a mode
  that is sent once has to be sent again then, as `m_mouseReported` is.
- `lib/wui/web/terminal.js` shows what `ansi-emitter.cpp` and `restore-sequences.h` send. A new
  sequence goes there too, and into `tests/test-wui-terminal.js`; so does the table in
  `unicode-width.cpp`.
- `applyAttachedProps()` works out the whole Yoga style of an item before every layout, from
  its `Tui.*` hints, its explicit size and what the widget's constructor had set. Set flex,
  size and margins nowhere else, and each value once: two different ones per frame make Yoga
  lay out everything again. A container presets its direction with `presetFlex()`; what
  depends on the result of the layout calls `layoutAgain()` (`TuiGrid`).
- `applyLayoutResults()` takes the rectangle (`takeLayoutRect()`) and emits nothing: the
  signals come from `layoutTree()`, when all items have their place. A hidden item keeps its
  last one.
- Focus: hiding, unlinking or destroying the item that has it moves nothing at once;
  `recoverFocus()` does before the next frame or key. Ask with `requestFocus()`, which knows
  about modal overlays. `setFocusedItem()` runs handlers: look at `m_focusedItem` after.
- Mouse positions are in the coordinates of the item that gets the event (`surfaceOrigin()`):
  what is in a `clipsChildren()` container has its place in the content of that.
- Only overlays that are on the screen are in `m_overlays` (`syncOverlays()`); what is below
  the topmost modal one gets no focus, key or click.
- A widget with a skin role draws in `drawLook(p)` and measures in `measureLook()`, never in
  `paint()`: `TuiItem` calls them inside border and padding, and for the look beside children
  (`TuiCppLook`). Mouse and cursor positions count from `lookRect()`. What changes the size
  calls `lookChanged()`; the twin in `lib/tui-qml` draws the same cells
  (`test-tui-skin-twins.js`).
- A widget with `fg` and `bg` derives from `TuiWidget`, one that is pressed from `TuiAbstractButton`.
- Lists of rows derive from `TuiRowView` (`widgets/row-view.h`). A script may set an index or
  a position before the model or the size is there: keep what was asked for (`m_wantedIndex`,
  `Scroll::wanted`), clamp when it is known. What depends on the size is fitted in
  `applyLayoutResults()`; its signals go through `takeGeometryChanges()` /
  `emitGeometryChanges()`.
- `mousePressEvent()` of a widget starts with `if (!isLeftPress(ev)) return;`.
- `clipsChildren()` containers paint into a `CellBuffer` that is a window on a larger surface
  (`setOrigin()`): never make a buffer as large as the content. The view follows the focus in
  `revealFocused()` / `reveal()`. The scroll bar has a column of its own
  (`TuiViewport::barColumns()`): count with `viewportWidth()`, not with `contentRect()`.

## Quirks (numbers per `plans/014-v4-quirks.md`)

27. **`TuiItem` default property is `data`**: `TuiItem*` → `children`, other
    `QObject*` → `resources` (so `Timer`/`Process` go inside `Screen {}`).
28. **No C++ `eng->throwError()` in `componentComplete()`** — blocks later
    timer/signal dispatch. `qWarning()` non-fatal init failures.
29. **No two `Binding {}` on one property** — use property expressions.
30. **Bindings fire before `componentComplete()`** — keep `scheduleRender()`'s
    `m_renderPending` guard.
