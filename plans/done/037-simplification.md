# Less code, fewer comments

Status: **done** (2026-12-29 to 2026-12-30), all slices. Baseline commit: `8573563`.

One slice per session, as in plan 030; this file carries the state between them. No change of
behaviour in any slice.

## Measured

100k lines of code, 20k of comments (`.cpp .h .js .mjs .qml .sh`, CMake). Production code repeats
little: 313 lines in `lib` and `app` (runs of 6 lines or more). What there is to gain is in the
comments of `lib` and `app`, about 11.5k lines, and in the tests, with 2,900 repeated lines.

## Rules for comments

1. A comment stays if it says what the code cannot: why, what goes wrong otherwise, an invariant, a
   unit, where a value comes from. As short as it can be said.
2. Out: what the next line does, how it was before, how it was found, what was not done, praise.
3. One home for each explanation. The function that does it has it, its callers do not. What is in
   `docs/`, `CLAUDE.md` or a plan is not told again: one pointer, if the reader needs it.
4. The head of a file: what it is for and who uses it, about five lines. A protocol or a set of
   options belongs into `docs/`.
5. A reason for security or a race is never dropped, only shortened. One that is written nowhere else
   and too long for the code goes to the plan of its subject.
6. In a header the contract stays: ownership, thread, errors, the form of what is returned.
7. A comment that does not fit the code any more is checked against the code, not just reworded.

## Rules for code

- Commits that change comments change nothing else: `scripts/comment-only.py` compares the code
  without them and has to say `same` for every file. It does not see where a comment stands: read the
  diff as well. HTML and CMake files it does not know, and a comment in a script inside a C++ string is
  code to it.
- Code gets commits of its own: dead code, a helper for what is there three times, a simpler form of
  the same. Not a new layer to save a few lines.
- Kept on purpose (plan 030, slice 15): `js-keys.h` / `tui-keys.h` and other copies between libraries
  that must not depend on each other.
- Kept as well: the connection in `lib/web/device-client.js` and `wui.js` (ping, retry, login). Each is
  one file that a page loads by itself, and a third one would be a request more for both.
- The tests of the area run after each slice, the full suite before a commit of code.

## Slices

| # | Paths | Comment lines | State |
|---|---|---|---|
| 0 | Pilot: `app/qorejs/serve-state-host.js` | 236 → 61 | done |
| 1 | `app/qorejs`, the rest | 1,808 → 824 | done |
| 2 | `lib/qore-core`, `lib/qore-runtime`, `app/qoreml` | 1,040 → 571 | done |
| 3 | `lib/tui`, `lib/tui-qml` | 2,053 → 1,097 | done |
| 4 | `lib/wui`, `lib/web`, `lib/cli-web` | 1,424 → 932 | done |
| 5 | `lib/*.js`, `lib/*.qml`, `lib/keyed-list` | 1,192 → 584 | done |
| 6 | `lib/qt-bindings` | 2,214 → 1,076 | done |
| 7 | `lib/log`, `lib/log-view`, `lib/qore-qml` | 492 → 327 | done |
| 8 | Tests: one helper for the 55 that drive a program on a pty | (all lines) 3,922 → 916 | done |
| 9 | `examples`, `site`, `cmake`, `packaging`, `scripts`, comments of the tests | 8,590 → 5,644 | done |

## Status record

- **Pilot** (2026-12-29): the file went from 611 to 434 lines. Two comments described functions that had
  moved to `remote-shared.js`, one of them above a variable nobody used; the list of frames in the head
  had fallen behind the one in `docs/tui/15-device-state.md`. 61 tests of the remote modes pass.
- `scripts/comment-only.py` was checked on every file of the repository: what it leaves of 367 C++ files
  is what `g++ -fpreprocessed` leaves, and `node --check` and `qmlformat` accept what it leaves of the
  JavaScript and QML files. The exceptions, six files, are down to those tools.
- **Slice 1** (2026-12-29): 34 files of `app/qorejs` and `app/qorejs-ca`. Out went the settings and routes
  that the documentation has too, and the same reasons told in up to three hosts. The one about
  the cap for unidentified peers is at `maxPending()` now, the one about the race when a host looks for its
  own log category at `discoverOwnCategory()`. One comment had come to stand above another function
  (`moduleWebDirs()`).
  Code: in `remote-shared.js` a function nobody called (`injectRemoteRecord`), a parameter that was always
  true, two exports without a user.
  Checks: 416 tests, 0 failed; the wasm build and its three tests in Chrome.
- **Slice 2** (2026-12-29): 37 files. The contracts of `repl.h` and `session.h` stay in the headers, only
  shorter; their usage is in `docs/qorejs/07-async.md` and `08-repl.md`. Wrong by now were: the stack in
  what `Repl::evaluate()` returns for an error, and strings that `signature()` was said to skip. The lines of
  dashes between functions stay (about 1,100 in the `.cpp` files): they are layout.
  Code: `chainBefore()` in `repl.cpp` for what `complete()` and `signature()` had each; `aliasModule()` in
  `runtime-setup.cpp` instead of one function for `Qore` and one for `Log`.
  Checks: 416 tests; old and new `repl.cpp` give the same for 44,616 calls of both functions.
  Left: `x().foo.` completes the members of a global `foo`, as before. (Fixed after slice 9.)
- **Slice 3** (2026-12-29): 82 files. The numbers in the table are without the lines of dashes (726), which
  the first count had in it. Wrong by now were: that `mouseEnabled: "on"` goes down to the children, and
  that the `keyEvent()` of an item always returns false. The heads in `lib/tui-qml` told what the C++ widget
  does, each once more; now they name its file.
  Code: `TuiWidget` (`fg`, `bg`) under six widgets, `TuiAbstractButton` (text, keys, click) under `Button`,
  `Checkbox` and `RadioButton`, what `StreamTty` and `TelnetTty` had twice in `DeviceTty`, one `CellWriter`
  for the full and the partial frame. `Render.hasDiffSupport()` is gone: it was always true, and only a
  test asked for it.
  Checks: 416 tests; old and new emitter give the same bytes for 80,000 random pairs of buffers and tiers;
  the wasm build and its three tests in Chrome.
  Left: `Screen.ttyProtocol` is documented as `"auto"` by default but is empty, so the `ttyProtocol` a device
  names itself (Wui's `Terminal`: `"stream"`) is not looked at unless a document sets `"auto"`.
  (Fixed after slice 9.) And the D-Bus tests share the session bus: with 18 jobs at once four of them heard
  each other and failed. (Fixed after slice 9.)
- **Slice 4** (2026-12-30): 33 files. The frames that `wui-sync.h` and the hooks that `wui.js` listed in
  their heads are in `docs/wui/spec.md` and `docs/wui/README.md` only; the seven rules for what a browser
  sends are in `wui-sync.h`, and `wui-sync.cpp` names them by number. The spec pointed to `wui.js` for the
  hooks and points to the documentation now.
  Code: `delegate` and the loop that updates until nothing asks for it again are in `WuiSlot`, where
  `Repeater` and `Route` each had them; one way from an element to its page instead of four; `close()` of
  both browser clients is `_stop("closed")`; three functions of `CliView` filled a form, one does now. Gone:
  `WuiSync::anyLive()`, `WuiRoute::delegateItem()`, and a check for `<dialog>` that `requestModal()` had made.
  Checks: 416 tests; the wasm build; the seven tests that take a browser, in Chrome.
- **Slice 5** (2026-12-30): 14 files. `lib/cli.js` still told the open questions and steps of plan 018 it was
  built from; what a user of it needs is in `docs/qorejs/15-cli.md`. The heads of the `bluez-*.js` files had
  the rules that `docs/qorejs/06-qore-namespace.md` has. Wrong was what `splitPath()` said of "/": it is absolute.
  Code: `lib/prompt-line.js` has the history and the columns that the prompts of the REPL and of the CLI each
  had. In `cli.js` one way to build a node instead of four, one `evalJs()` and one `firstWord()` for the `js`
  command, one loop for `export`; gone are `buildTree()`, `execFind()` and `pathToString()`, which did what
  something else does. 2,050 lines are 1,683.
  Checks: 417 tests, one of them new (`test-prompt-line.qml`); old and new `cli.js` give the same for 160,000
  random lines (text, completion, help, prompt), old and new columns for 6,000 lists; the wasm build and seven
  tests in Chrome.
  Kept: three UTF-8 encoders (`qr.js`, `ble-frames.js`, `bluez-common.js`). Each file is loaded by itself.
- **Slice 6** (2026-12-30): 128 files. The numbers in the table are without the lines of dashes, which the first
  count had in it. Wrong by now were: that inherited enums do not reach a script (`register-all.cpp`), and
  that `process()` of the command line parser exits by a timer.
  Code: `KeepAlive` in `gc-pin.h` for what 14 classes each had to keep the process and the object. The
  three BlueZ elements export one class, `JsBluezObject::Export`, instead of one each, and answer in
  `handleCall()`. `sqlErrorFor()` for both `lastError()`. Functions of one line in `sql` and `network` moved
  into the class. Gone are four things without a user. 17,740 lines are 15,828.
  One difference, in a host without an `EventTracker` only: a socket, server or port that is closed can be
  collected now, before it stayed until the engine went.
  Checks: 417 tests; the wasm build and eight tests in Chrome; the suite under AddressSanitizer without a
  report (what failed there are limits on memory, and tests that preload a library); old and new BlueZ
  elements give the same answers to 3,784 D-Bus calls.
- **Slice 7** (2026-12-30): 26 files. `lib/log` was short already, since plan 030 had been through it. The
  heads in `lib/qore-qml` told what Python and Node call the same; what a function does is in
  `docs/qorejs/06-qore-namespace.md`. Wrong by now were: that the QML module `Qore` is Sys, Crypto and Bytes
  only, that the qorejs host registers `TcpSocket`, that a type unknown to `Mime` is always "valid: false",
  and that a warning of the callback backend would come back to it.
  Code: `LogCore::handle()` for the two message handlers, which differ in one call. The filter takes the
  names of the levels from `logTypeFromLabel()` instead of having its own list.
  Checks: 417 tests; the wasm build and eight tests in Chrome; `lib/log/tests/check-standalone.sh`; the old and
  the new filter give the same for 54,000 cases.
  Left: a callback backend that throws is told on stderr past the log. `report()` could do that, as for the
  other backends. (Fixed after slice 9.)
- **Slice 8** (2026-12-30): `tests/helpers/pty.sh` and `terminal.py` (130 lines), and 55 tests that use them.
  Each had its own fork, read loop, timeout and check of the exit code. `test-tui-tty.sh` takes only the start
  from them: it reads slowly on purpose. `test-serial-hangup.sh` stays: its pty is a device, not a terminal.
  Different now: a test waits for a text, or until nothing comes, where several slept 0.5 s. Every one wants
  exit code 0, where `test-tui-repeater.sh` and `test-tui-resize.sh` took any. `test-tui-shift-tab.sh` was
  content with what the first Tab did. `test-tui-logview.sh` needs no `pyte` any more, so it runs everywhere.
  Checks: 417 tests, three skipped; the 54 with a `Program` at once, twice. With a `send()` that types
  nothing all of them fail but the three that type nothing; with a program that ends with 3, or not at all,
  all but `test-serve-mouse.sh`, which kills its programs.
  Left: `test-tui-focus.sh`, `test-tui-keys.sh` and `test-tui-keypress.sh` see only the last key. The others
  are typed, but no one looks at what came of them. (Fixed after slice 9.)
- **Slice 9** (2026-12-30): about 380 files, comments only. `examples` 2,450 → 1,414, the tests 5,720 → 3,905,
  `CMakeLists.txt` 85 → 30. `site`, `cmake` and `packaging` were short already. In the examples stays what
  teaches the reader: how to run it, and what goes wrong otherwise. A test in a shell script names its
  fixture, which says what is checked; before, both did. Wrong by now were: that a signal with several arguments
  gives a script only the first (`test-qprocess.js`), that a device refuses a second client
  (`rung5-wire.js`), and that `Qt.quit()` in a served document ends the host (`serve-app.qml`).
  One line of code: `wasm-site-check.js` expects an error in line 13 of `hooks.js`, no longer in 15.
  Checks: 417 tests, three skipped; the wasm build and eight tests in Chrome.
  Left: `test-dbus-binding.sh` wants a timeout of 200 ms to take at least 190. Qt's timers may be 5 % early,
  and once it was 189. (Fixed after slice 9.)
