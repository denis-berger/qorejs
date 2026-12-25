# TUI / custom command interface launched from inside the REPL

> **Status: approach 3 LANDED (2026-07-28), fullscreen tier included.** The
> design below is what was built, with three corrections marked inline (search
> "CORRECTION"). Shipped surface: a `tui` global installed ONLY by the Tui
> front-end (`app/qorejs/tui-host.{h,cpp}`, installed in `runReplTui`) with
> `open(url[, props]) -> Promise` / `close()` / `busy()`; the front-end wiring in
> `app/qorejs/repl-tui.qml` (`Connections { target: tui }` → hide prompt, flip
> the region fullscreen, `createObject` + `adopt`, `done` → destroy → restore →
> settle). Nesting rejects, `Ctrl-C` cancels the modal rather than the session,
> and a document with no `done` signal is refused rather than wedging the prompt.
> Bare names resolve CWD-then-import-path (there is no `__filename` at a prompt).
>
> The fullscreen tier came from the terminal layer, not from destroying and
> recreating a Screen: `TuiTerminal::setPlacement()` flips
> Fullscreen↔InlineBottom at runtime (alt-screen enter/leave, restore-sequence
> re-push, forced full re-emit at the new `originRow`), exposed to QML as
> `InlineRegion.fullscreen`. `overlaysSupported()` became a terminal capability
> (`TuiTerminal::supportsOverlays()`), so a `Popup` works while the region holds
> the screen. `log()` has no scrollback while fullscreen, so lines are buffered
> and replayed on the way back. See `plans/011-tui-terminal-abstraction.md` §5.
>
> Two fixes fell out of building it: **`~TuiItem` never cleared the screen's raw
> `m_focusedItem`/`m_mouseGrabber`**, so destroying a focused item — exactly what
> a modal does on teardown — segfaulted the next key dispatch
> (`TuiScreenBase::itemDestroyed`, regression `tests/tui/test-tui-focus-destroy.sh`
> reproduces the crash without it); and **`createObject(parent)` only sets the
> QObject parent** — the declarative `data` default property is what routes an
> item into the visual child list — hence the new `TuiItem::adopt()` plus a
> public `grantInitialFocus()` (a dynamically created item has no screen when its
> `focus: true` is applied, so nothing requested focus on its behalf).
>
> Tests: `tests/tui/test-repl-modal.sh` (pty), `test-tui-placement.sh` +
> `test-tui-focus-destroy.sh` (headless `QOREJS_TTY=buffer`). Example:
> `examples/repl-picker.qml`. Docs: `docs/qorejs/08-repl.md`.
> Still open from the table below: nesting semantics beyond "refuse" (Q3) and
> cooked-mode upgrade (Q5, deliberately not built — feature-detect instead).

## Context — the question

Two framings of the same desire, plus a fun third:

1. **Forward.** While in `qorejs -i`, can a *function call* take control of the
   interactive channels (stdin/stdout/the TTY) to run a custom command/CLI
   interface, then hand them back to the REPL?
2. **Reverse.** Or is it better to have a *command prompt* (a custom CLI) that
   can launch a JS REPL on demand?
3. **The cool one.** From the REPL, launch a **command interface implemented as a
   full TUI** — step out of the line prompt into a purpose-built Tui screen
   against the live engine state, then back.

This doc records that (2) is already the designed+proven seam, (3) is the
worth-building one and is feasible, and (1) in its raw "function seizes the fds"
form is the wrong shape and should not be built as a first-class thing.

## What the codebase already gives us

- **The `repl` core is deliberately I/O-agnostic.** `Repl` (`lib/qore-runtime/repl.*`)
  evaluates a snippet and hands back a display string; it knows nothing about how
  the line was read or how the result is drawn (`repl.h:18`). Public surface:
  `evaluate` / `evaluateLogged` / `isComplete` / `complete` / `signature`. That
  asymmetry is *why* a host can embed it.
- **The reverse seam is already proven.** `installRuntimeOn(engine, tracker, opts)`
  (`lib/qore-runtime`) wires the runtime onto any engine; `examples/embed/console-server.cpp`
  and `examples/telnet-repl.js` are custom command loops (socket servers) that
  drive `repl.evaluateLogged`; `examples/sqlite-repl.js` is the same shape in
  miniature — a custom command interface that owns stdin. Any of these could grow
  a `.js` command that drops into `repl.evaluate`.
- **Two front-ends own their channels — differently — and never yield.** Cooked
  mode arms a `QSocketNotifier(STDIN_FILENO)` once and re-prompts the instant
  `evaluate` returns (`repl-mode.cpp:24`, `:99`). The Tui front-end
  (`app/qorejs/repl-tui.qml`, an `InlineRegion { Input {} }`) owns the terminal
  via the Screen and feeds keys to the `Input`. There is **no suspend/resume hook**
  anywhere in the `repl` API.
- **Inline ↔ fullscreen are two configs of one TuiTerminal** (per
  `plans/011-tui-terminal-abstraction.md` §5).
  **CORRECTION (was stale):** the `s_active` one-per-process singleton is long
  gone — the registry is a `QSet<TuiScreenBase*> s_screens` and the guard is
  one-CONTROLLING-TERMINAL-per-process, so several screens already coexist. What
  actually blocked a second fullscreen Screen beside the REPL's InlineRegion is
  that guard (both want the controlling terminal), not a singleton. The shipped
  answer keeps ONE screen and flips its terminal's `Placement`
  (`TuiTerminal::setPlacement`, `InlineRegion.fullscreen`); `Screen` and
  `InlineRegion` remain separate QML types.
- **Shared engine + shared event loop.** A TUI launched from a REPL line would
  ride the *same* `QCoreApplication::exec()` the REPL already runs, so
  timers/signals/promises keep firing and — crucially — the TUI operates on the
  **live engine state** built at the prompt. A subprocess can't share that.

## Why "a function seizes the channels" isn't there today (and is the wrong shape)

When a line is submitted, `repl.evaluate(src)` runs **synchronously** inside the
input handler — cooked mode's `onReadyRead` (`repl-mode.cpp:36`) or the Input's
submit signal — and returns a display string. While it runs the event loop is not
spinning; the moment it returns, the front-end re-arms and re-prompts. So a
called function has no moment in which to say "hold off on the next line — I'm
driving the terminal" — and even if it tried, the `QSocketNotifier` is still
armed (it would steal the next bytes) and the Screen is still feeding the Input.

Building a raw "give me stdin/stdout" primitive would have to:
- add a suspend/resume or channel-accessor to the `repl` API (today it has none),
- reconcile **two different channel owners** (notifier+fd in cooked mode; Screen
  in Tui mode), and
- guarantee terminal restore on every exit path (the crash-safe-restore problem
  `plans/011-tui-terminal-abstraction.md` §5.3 exists to solve).

Every concrete use case maps onto one of the cleaner shapes below, and a seizure
primitive fights the one invariant ("the core never touches fds") that makes the
whole embedding story work. **Recommendation: don't build it.** Model a TUI
launch as a *nested/modal UI the front-end hosts on request*, not as the
evaluated function grabbing fds.

## Three approaches (difficulty gradient)

### 1. Line-oriented commands → reverse/embed — DONE-shape, already the seam

If "custom command interface" means *line commands*, write it the reverse way:
own the channels from the start (a script or an embedded host) and host the JS
REPL inside it via `installRuntimeOn` + `repl.evaluate`. This is
`console-server.cpp` / `telnet-repl.js` / `sqlite-repl.js` today. No new work.

### 2. `.foo` dot-command registry — cheap, stays inside `-i`

If the real want is "`qorejs -i` plus my own `.foo` commands," that's a small,
self-contained addition with **no channel handoff**: a JS-backed registry of
dot-commands consulted in `ingestLine` (`repl-mode.cpp:84`) and the Tui submit
handler, mirroring the existing `.exit` / `.help` (IPython-magics territory).
Probably the highest value-per-line if the goal is "extend the existing REPL."
Orthogonal to (3) and composes with it. For a **rich** (RouterOS-style)
hierarchical command interface — navigation, context help, completion, a common
verb set — the concrete framework is designed in `plans/018-hierarchical-cli.md`;
the dot-command registry is its lightest possible host.

### 3. Modal TUI launched from a REPL line — the cool one

The case where the forward direction earns its keep: a full TUI command
interface that must share **live REPL state** (the objects, the open DB, the
configured socket — whatever you built at the prompt). Implemented as a
**front-end modal**, not fd seizure:

- The evaluated function **can't block** (a blocked event loop can't render or
  handle keys), so it *posts a request* and returns from `evaluate` immediately:
  ```js
  repl.open("db-browser.qml", { db: myDb }).then(row => console.log("picked", row));
  // or, fire-and-forget (no return value needed):
  repl.open("db-browser.qml", { db: myDb });
  ```
- The front-end observes the request **after** the submit handler unwinds (the
  request is delivered via a `QueuedConnection`, so the Input is idle and the
  QML tree is safe to mutate), swaps the InlineRegion's child from `Input` to the
  loaded command-interface component, runs it, and on its `done`/close swaps
  back to the prompt and resolves the promise.

The user's own `.then(...)` runs **inside the submitted line's `evaluate`**, so
this satisfies quirk #33 (promise reactions must attach within an evaluate) —
the modal doesn't need the risky post-evaluate C++ `.then` path.

**Two tiers, depending on the terminal abstraction:**

- **Inline-overlay modal.** **CORRECTION (was wrong):** this was NOT feasible
  today. `TuiInlineRegion::overlaysSupported()` returned a hardcoded `false` and
  `TuiPopup::doOpen` turned an inline `Popup` into a `qWarning` + forced-closed —
  so the "MVP without the terminal abstraction" did not exist. Overlays are now
  a terminal capability that follows placement, which means the inline tier and
  the fullscreen tier are the same code path, not two.
- **Fullscreen modal — LANDED, and it did not need the Screen/InlineRegion
  merge.** The prediction ("a modal is just flipping that config for the
  duration") held exactly; what it over-estimated was the prerequisite.
  `TuiTerminalConfig::Placement` — plus `size()`/`originRow()`/`altScreen()` —
  already existed from slice B; only a runtime `setPlacement()` was missing.
  Scrollback and the crash-safe restore both survive: the alt-screen never
  touches the normal buffer, and the flip updates `TuiAnsiTty::setAltScreen` so
  LocalTty's signal-safe `doRestore` stays correct mid-modal.

## Contract sketch

Where does `open` live? Open question (below) — sketch assumes a `tui`/host
object exposed **only by the Tui front-end** (keeps the I/O-agnostic `repl` core
clean; cooked-mode/telnet hosts simply don't expose it). Core side:

```cpp
// Lives on a small host object (not Repl itself), exposed to JS as e.g. `tui`
// and to QML as a property on the repl-tui root. Only the Tui front-end creates it.
Q_INVOKABLE QJSValue open(const QString& url, const QJSValue& props);  // → Promise
signals:
    void modalRequested(const QString& url, const QJSValue& props,
                        const QJSValue& resolve);   // delivered QueuedConnection
```

`open()` creates a pending `QJSValue` promise, stashes `url`/`props`/`resolve`,
and emits `modalRequested` via a queued connection — so it fires *after* the
current `evaluate`/submit unwinds (the QML tree is then safe to mutate). The
front-end (`repl-tui.qml`) wires it:

```qml
Connections {
    target: tuiHost
    function onModalRequested(url, props, resolve) {
        input.visible = false                       // pause the line prompt
        var comp = Qt.createComponent(url)
        var view = comp.createObject(root, props)   // shared engine → live state
        view.done.connect(function(result) {
            view.destroy()
            input.visible = true                    // resume the prompt
            input.forceActiveFocus()
            tuiHost.resolvePromise(resolve, result) // unblock .then
        })
    }
}
```

**CORRECTION — three things in that sketch do not work as written** (see
`app/qorejs/repl-tui.qml` for what shipped):

1. **`forceActiveFocus()` does not exist** in this codebase, and
   `TuiItem::setFocus` is a no-op when the flag is already `true` — the REPL's
   `Input` is declared `focus: true`, so re-showing it re-requests nothing. The
   prompt must drop focus (`inp.focus = false`) *before* hiding and set it again
   after showing.
2. **`createObject(root, props)` only sets the QObject parent.** It is the
   declarative `data` default property that routes an item into the visual child
   list, so the modal would never lay out or paint — hence the new
   `TuiItem::adopt(child)`, plus `grantInitialFocus()` afterwards (the modal's
   own `focus: true` was applied while it had no screen).
3. **The promise's `resolve` is not a signal parameter.** No signal in this tree
   carries a `QJSValue`; the host keeps resolve/reject as members and the
   front-end calls `tui.settle(result)` / `tui.fail(message)`. The signal carries
   `(QString url, QVariantMap props)` only.

The loaded component is just a normal Tui document — it sees the same globals
(`db`, `repl`, `QFile`, …), can call back into `repl.evaluate`, and closes itself
by emitting `done(result)`. No fds are touched by JS at any point.

## Open questions

| # | Question | Notes |
|---|----------|-------|
| 1 | Where does `open` live? | `repl.open` (convenient, ubiquitous, but couples the I/O-agnostic core to "a TUI front-end exists") vs a `tui`/host object exposed only by the Tui front-end (clean, needs feature-detect). Lean host object. |
| 2 | Inline-overlay now vs wait for fullscreen? | Inline `Popup` modal is an MVP without the terminal abstraction; fullscreen modal is the real goal and depends on `011-tui-terminal-abstraction.md` §5. |
| 3 | Nesting / re-entrancy | Can a modal call `tui.open` again (nested modals)? Easy to forbid initially; decide the stack semantics. |
| 4 | Promise lifetime across front-end swap | Hold the `QJSValue` promise + `resolve` on the host object (not the QML view) so a GC churn during swap can't drop it (cf. quirk #33's C++ `.then` trap). |
| 5 | Cooked-mode behavior | `tui.open` is a no-op/throw with no TUI front-end — or cooked mode could *upgrade*: if stdout is a TTY, spawn the Tui front-end to host the modal, then drop back. Probably not worth it; just feature-detect. |
| 6 | Error/teardown on abnormal modal exit | A modal that throws or is killed must still restore the prompt (crash-safe restore, §5.3 of the terminal-abstraction doc). |
| 7 | Composes with dot-commands (approach 2)? | `.foo` could itself be `tui.open("foo.qml")` — the registry and the modal are orthogonal seams. |
| 8 | Component URL resolution | `tui.open("db-browser.qml", …)` — resolved against cwd, the QML import path, or a search path? No `__filename` in a REPL to anchor a relative path; a bare name most naturally means cwd (like a script arg) or the import path (like a QML `import`). Pick one and document it. |

## Key insights

1. **The reverse is already the seam.** "Command prompt launches a JS REPL" is
   `installRuntimeOn` + `repl.evaluate`, proven by the socket/console examples.
   For line commands, do that — don't seize channels from inside `-i`.
2. **`evaluate` is synchronous; the front-end owns channels and never yields.**
   That's the structural reason a takeover primitive doesn't exist, and building
   one reconciles two different channel owners. Not worth it.
3. **Model a TUI launch as a front-end modal, not fd seizure.** The evaluated
   function *posts a request* (`tui.open(url, props)` → promise) and returns; the
   front-end swaps the QML child via a queued signal once the submit unwinds.
   This preserves "the core never touches fds" — the embedding invariant.
4. **It shares live state for free.** Same engine, same event loop → the modal
   sees every object you built at the prompt. A subprocess can't; that's why the
   forward direction is the right call *only* for the TUI case.
5. **Inline-overlay is an MVP; fullscreen wants the terminal abstraction.** The
   `Popup` machinery gives a near-term modal; the real fullscreen command
   interface is blocked on Inline/Fullscreen becoming one TuiTerminal's config.
6. **Quirk #33 is satisfied by construction.** The user's `.then` attaches inside
   the submitted line's `evaluate`; the modal must resolve the promise via a
   held `QJSValue`, never a post-evaluate C++ `.then`.

## Related — the rendering-stack family

These three docs share one substrate — the
`TuiAnsiTty → TuiTerminal → Screen` stack and the Inline/Fullscreen `Placement`
unify (`011-tui-terminal-abstraction.md` §5) — and split along two orthogonal axes
of "what drives the `Screen`":

- **`011-tui-terminal-abstraction.md`** — the *enabler*. Decouples the scene graph
  from the terminal so the Screen is drivable along two independent axes:
  **transport** (which fd/socket feeds `TuiAnsiTty`) and **placement**
  (Fullscreen vs Inline as one `TuiTerminal` config).
- **`009-tui-remote.md`** — the **spatial** axis (local↔remote: where the document
  and state live). Needs terminal-abstraction's *transport* half
  (`SocketAnsiTty` = rung 2) plus the scene-graph-as-sync-target (rung 4).
- **This doc** — the **temporal** axis (prompt↔modal, one process). Needs only
  terminal-abstraction's *placement* half (§5) + crash-safe restore (§5.3) +
  the scene-graph swap (§3) — **not** the transport half. The inline-overlay
  MVP needs none of it; the fullscreen modal is what's blocked on §5.

The two axes are independent and compose: a modal launched from the REPL can
itself be a `tui-remote` rung-5 view — `tui.open("dash.qml")` where `dash.qml`
does `import Device` against a served RPi. `005-interactive-hosting.md` item **D**
("TUI over a transport") is the join: its remote half is `tui-remote`, its
local half is this doc.

```
tui-terminal-abstraction   rendering enabler (transport + placement + restore)
   ├── tui-remote          spatial axis:  drive the Screen across a network
   └── tui-from-repl       temporal axis: drive the Screen from a nested modal
interactive-hosting (D)    = tui-remote (remote half) + tui-from-repl (local half)
```

Beyond the rendering stack: the concrete **command-interface framework**
(RouterOS-style modal CLI) is `plans/018-hierarchical-cli.md` — not part of the
family above, but the realization of this doc's "custom command interface,"
hostable via approaches #2 (dot-commands) and #3 (modal TUI).


## Status record (moved from CLAUDE.md, 2026-10-04)

Verbatim copy of the CLAUDE.md "Open topics" entry, moved here to keep
CLAUDE.md short. CLAUDE.md keeps a short summary + the rules that bind new code.

- **TUI from the REPL** — `plans/done/019-tui-from-repl.md`: **LANDED (2026-07-28)**, the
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
