# Interactive hosting: REPL, embedded console-over-transport, multiple engines

## Context

Three related ideas, all about turning qorejs from a batch script runner into
something interactive and/or embeddable:

1. **REPL** — interactive `qorejs` prompt; possibly a rich one built with `Tui`.
2. **Embedded console over a transport** — drop the JS/QML engine into an
   *existing* Qt app, expose a REPL/TUI over a TCP socket, connect with
   telnet/nc to poke at the running app.
3. **Multiple instances** — many such REPLs / QML-TUIs at once. One engine
   or many?

This doc records what the current architecture already supports, what each
idea actually requires, and the difficulty gradient — so we can decide which
(if any) to pursue. Status: feasibility analysis, not a committed milestone.

## What the codebase already gives us

- **The runtime is not tied to a global engine.** `makeRuntime(scriptPath, args)`
  (`src/engine-setup.cpp`) builds a `QQmlEngine` + `EventTracker` and calls
  `registerQtBindings(engine, tracker)` / `installTimers/Promise/Exit(...)`
  — all take the engine **by reference**. Any host can construct an engine and
  register the bindings onto it.
- **Multiple engines already coexist.** `src/worker.cpp` constructs a fresh
  `QQmlEngine` + `EventTracker` + `QEventLoop` *inside each Worker thread's
  started-lambda* (quirk #24) and calls `registerQtBindings(engine, tracker)`.
  This is concrete proof the binding layer is re-entrant per engine.
- **Auto-quit is per-engine and overridable.** `EventTracker` is an instance
  (not a singleton) with `setQuitFn(...)` — Workers redirect it to
  `loop.quit()` instead of `QCoreApplication::quit()`. An embedding app can
  set it to a no-op so the engine never tries to kill the host. `disableAutoQuit()`
  exists too.
- **Async TCP bindings exist.** `TcpServer` / `TcpSocket` (`js_tcp_server.*`,
  `js_tcp_socket.*`, registered in the `Qore` URI) with `listen`,
  `nextPendingConnection`, `readAll`/`readLine`/`write`, and tracker-aware
  lifecycle (`retainTracker`/`releaseTracker`).
- **`qoreml` (`src/qoreml-main.cpp`) is the minimal-host template** — a bare
  `QCoreApplication` + `QQmlEngine` + import-path wiring. The pattern for
  embedding into a third-party Qt app.

## The one hard constraint

**Terminal I/O is hardwired and single-instance.**

- `TuiScreenBase` enforces `static TuiScreenBase* s_active` →
  "only one Screen or InlineRegion allowed per process" (`tui-screen-base.cpp`).
- It reads input via `QSocketNotifier(STDIN_FILENO, ...)`, queries size via
  `ioctl(STDOUT_FILENO, TIOCGWINSZ, ...)`, and `RawMode` saves/restores the
  local TTY `termios` in process-global statics (`raw-mode.cpp` anon namespace).

So: **multiple engines = fine. Multiple *terminals* = not, as written.** Core
(non-TUI) qorejs reads no stdin at all, so a plain REPL or a socket console
sidesteps this entirely; only a *TUI over a transport* runs into it.

## The difficulty gradient

### A. Plain stdin REPL — **DONE** (2026-06)
- Landed as `qorejs -i` / `--interactive` (`app/qorejs/repl-mode.*` + the shared
  `Repl` core in `lib/qore-runtime/repl.*`). Fork resolved: **cooked-mode line
  input over a `QSocketNotifier`**, event-loop-native — async output interleaves
  and `exit()` works, no linenoise (blocking → fights the event loop) and no
  GNU readline (GPL). Multi-line via brace balancing; EOF
  (Ctrl-D / closed pipe) abandons pending async like Node. Covered by
  `tests/test-repl.sh`. New V4 quirk #33 (promise reactions must be attached
  inside an `evaluate`, not via a post-evaluate C++ `.then` call).
- **Editing + history upgrade — DONE (2026-06).** The cooked-mode reader is now
  the *fallback* path (piped stdin / non-TTY). On an interactive TTY, `qorejs -i`
  loads a **Tui front-end** (`app/qorejs/repl-tui.qml`, an
  `InlineRegion { Input {} }` embedded as `qrc:/qorejs/repl-tui.qml`, launched by
  `runReplTui`) that adds real line editing (cursor/Home/End/Backspace), **Up/Down
  history** persisted JSON-per-line to `$HOME/.config/qorejs/history`, and
  multi-line continuation — all over the *same* shared `repl` core via
  `repl.evaluateLogged` + the new `repl.isComplete` (the brace-balancer lifted out
  of the cooked-mode front-end so both share one implementation). History recall
  rides two new generic `Input` signals (`upPressed`/`downPressed`), keeping the
  host-agnostic `Tui` plugin free of any REPL concept. Covered by
  `tests/test-repl-tui.sh` (drives a real pty). This is the *local* slice of D;
  the transport/remote half (below) is still open.
  - **Editing chords + modifier forwarding (2026-06).** The TUI `keyEvent`
    virtual now takes a `const tui::KeyEvent&` (`{ key, modifiers, text }`,
    threaded through all widget overrides + dispatch), so the `Input`
    widget implements Emacs/readline keys (Ctrl-A/E start/end, Ctrl-B/F char,
    Ctrl-W word, Ctrl-U/K kill). Ctrl-D is left to the host (REPL EOF/quit). QML
    handlers still read modifiers from the Screen's `lastModifiers` property
    (unchanged), so no `onKeyPressed` signatures broke. Also fixed two latent
    `InlineRegion` framework bugs the REPL surfaced: teardown (cursor-below +
    newline) now runs on `QCoreApplication::aboutToQuit` (the engine is leaked at
    exit so the destructor never fired), and `doRender` clears the region before
    a full redraw so a width-shrink doesn't leave a stale wider frame.
  - **TAB completion — DONE (2026-06).** `Input` emits a generic `tabPressed`
    signal (delivered only when the host sets `acceptsTab: true`, the same opt-in
    the Screen already used for `TextEdit`), and the Tui front-end drives
    `repl.complete(text, cursor)` — a front-end-agnostic `Repl` core method
    returning `{start, prefix, common, candidates}` that completes against the
    global object or a dotted base's members, extending the common prefix inline
    and listing candidates in the transcript when ambiguous. The `Tui` plugin
    stays REPL-unaware (the signal is generic, like `upPressed`/`downPressed`).
    Deferred: deep Qt meta-object method walk (`QFile.<TAB>` → `open`/`close`),
    wiring `complete` into the telnet sample, and a `Popup` candidate menu.
- New mode in `main.cpp`: no script arg (or `-i`) → REPL.
- New `src/repl.cpp`: `QSocketNotifier` on `STDIN_FILENO`, read a line,
  `engine.evaluate(line, "<repl>")`, print `result.toString()`.
- Persistent engine; **do not** call `tracker.topLevelFinished()` (or
  `disableAutoQuit()`) so it doesn't auto-quit; `exit`/Ctrl-D ends it.
- Caveats: V4 has no `async`/`await` (quirk #2); a result that's a `Promise`
  won't resolve inline — print a note or `.then`-print. Multiline input needs
  a "continue on incomplete parse" check.

**Line editing + history + completion (wanted for both shapes):**
- Cooked-mode `readLine()` gives you the *terminal's* basic line editing only,
  with **no history navigation and no completion**. Real in-REPL editing means
  raw mode + handling arrow keys / Ctrl-A/E/etc. ourselves, or linking a
  readline-style lib. On Buildroot, a vendored single-file lib (linenoise /
  replxx) keeps footprint sane vs. GNU readline; but see the synergy below.
- **History**: a ring buffer + Up/Down recall + persist to
  `~/.config/qorejs/history` (use the existing `QStandardPaths` binding). Cheap
  once raw-mode key handling exists.
- **Autocompletion**: enumerate `engine.globalObject()` properties for bare
  identifiers; for `foo.<TAB>`, evaluate `foo` and enumerate its properties.
  QObject members need meta-object walking (harder, can be phase 2). Tab handler
  shows common-prefix completion / a candidate list.

**Synergy — the two REPL shapes collapse into one.** The `Tui` module already
ships an `Input` widget (cursor movement, insert/overwrite, mouse-position) and
an `InlineRegion` (bottom-of-screen live input + `log()` scrollback above). A
"plain line" REPL built on `InlineRegion { Input {} }` gets line editing,
cursor, and a scrollback transcript essentially for free, and history +
completion become JS/QML on top — i.e. the plain REPL *is* a minimal Tui REPL,
and the rich one just adds panes. The catch is the `Tui` Screen/InlineRegion
owns stdin + raw mode (the `s_active` singleton), so eval must be wired as a
function the Input's `accepted` handler calls **in the same engine** (expose an
`eval`/`evaluate` binding, or use `Qt.createQmlObject` for QML snippets) rather
than a second stdin reader. A pure-C++ linenoise REPL stays an option if a
zero-Tui-dependency interactive binary is wanted.

### B. Embed engine in an existing Qt app — **DONE** (2026-06)
- Landed as the `qore-runtime` static library (`lib/qore-runtime/`), which
  exposes `installRuntimeOn(QQmlEngine&, EventTracker&, RuntimeOptions)` (wire
  all globals + Qt bindings onto an existing engine against an existing tracker)
  plus the `makeRuntime` CLI convenience wrapper. The wiring glue moved out of
  the `qorejs` executable into this linkable lib. `RuntimeOptions` toggles
  `installExitGlobal` / `installPosixSignals` so an embed doesn't let scripts
  kill the host loop or hijack its signal handlers; the host owns auto-quit via
  the existing `EventTracker::setQuitFn`/`disableAutoQuit`.
- **Multiple engines on one (main) thread, shared tracker** also landed here:
  the host constructs ONE `EventTracker` and calls `installRuntimeOn` per engine
  with it (the `thread_local` binding writes are idempotent for the same
  pointer; `registerQtBindings` now warns if two *different* trackers are bound
  on a thread, and `registerQmlBindings` is call-once). Demonstrated by
  `examples/embed/shared-tracker.cpp` (two engines, one tracker, one shared host
  `QObject`) and covered by `tests/test-shared-tracker.sh`. See CLAUDE.md
  quirk #22.
- A GUI variant — `examples/embed/repl-window.cpp` (a QApplication + QWidgets
  REPL window embedding one engine, the window exposed to JS as `ui`) — shows the
  same wiring under a GUI event loop and doubles as a minimal shape-A REPL.
  Widgets is opt-in (probed in CMake, skipped if absent); the qorejs binary and
  `qore-runtime` lib never link it. Covered by `tests/test-embed-gui.sh`
  (offscreen QPA).

### C. Console (REPL) over a TCP socket — medium; this is where "multiple" lives
- **JS socket-REPL sample — DONE (2026-06).** `examples/telnet-repl.js` is a
  line-oriented REPL reachable via telnet/nc, built entirely in JS on the
  `require('qore:network')` `QTcpServer`/`QTcpSocket` bindings + the runtime's
  shared `repl` global (`Repl::evaluate`, exposed in `installRuntimeOn` — the
  same core `qorejs -i` uses). Per connection it reads lines, calls
  `repl.evaluate(line)`, writes the formatted result back. Binds `127.0.0.1`
  (RCE by design; loopback only). One shared engine → state is shared across
  connections (a feature for poking at a box, a caveat for isolation). Sync
  results AND synchronous `console.log`/`print` output echo over the socket —
  `repl.evaluateLogged()` captures Qt messages emitted during each eval into a
  thread_local sink (the handler is swapped once, on first use) and returns
  `{result, log}`, so a connection's own console output is forwarded to it
  rather than the host stdout. Only output from LATER async settlement
  (Promise/timer callbacks that fire after the line returns) still hits host
  stdout, since it can't be attributed to a connection. Covered by
  `tests/test-telnet-repl.js` (spawns the example on a reserved port,
  round-trips a `QTcpSocket` client, asserts cross-line state + console
  capture).
- A **C++ embed variant** landed alongside it: `examples/embed/console-server.cpp`
  is the same REPL behind a plain C++ `QTcpServer` in a `QCoreApplication`, via
  `installRuntimeOn` + the shared `Repl` core called directly from C++. Same
  protocol, same per-connection console capture — proof the core is front-end-
  agnostic across both JS and C++ hosts. Built when Qt6::Network is found
  (`build/qore-console-server`); covered by `tests/test-console-server.js`
  (self-skips if the binary isn't built). Only this example links Qt6::Network;
  the qorejs binary and qore-runtime lib stay Core+Qml.
- A "console server": `TcpServer.listen()`, and **per connection** a worker
  thread with its own `QQmlEngine` + `EventTracker` + `QEventLoop` (reuse the
  `worker.cpp` pattern). Socket `readyRead` → accumulate command → `evaluate`
  → `write` result back. Telnet/nc just sees a line-oriented eval loop.
- **Multiple instances answer: one engine per connection, one thread each.**
  This gives each connection its own event loop + tracker (Workers already prove
  the model). Note same-thread multi-engine is *also* supported now (shape B) as
  long as the engines **share one tracker** — the async bindings read a
  `thread_local` tracker live (quirk #22), so the per-thread tracker must be one
  object; `installRuntimeOn` makes this the easy path. Per-connection threads are
  still preferred here for state isolation and a per-connection blocking eval
  loop, but "same thread is unsafe" is too strong — it's unsafe only if you bind
  *different* trackers.
- Could even be prototyped largely in JS using the existing `QTcpServer`/
  `QTcpSocket` bindings + an exposed `eval`, before committing C++.
- **Security: this is remote code execution by design.** Plaintext telnet, no
  auth. Fine as a *debug/maintenance console on a trusted embedded LAN*; should
  default to binding `127.0.0.1`, and ideally gate behind a token / Unix socket
  / SSH tunnel. Worth stating explicitly in the design.

### D. TUI over a transport (and multiple concurrent TUIs) — the big one
> Note: the *local* Tui-REPL slice of D (line editing + history for `qorejs -i`)
> LANDED — see section A. What remains below is the **remote/multiplexed**
> transport refactor, which is independent of that and still open. That remote
> half is designed in `plans/tui-remote.md`; D's local half — launching a TUI /
> custom command interface *from inside* the REPL — is captured in
> `plans/tui-from-repl.md`. Both consume `plans/tui-terminal-abstraction.md`
> (the rendering enabler); see `tui-from-repl.md`'s Related section for the
> family diagram.
- Requires **abstracting the terminal transport** out of `TuiScreenBase` /
  `RawMode` / the ANSI emitter: replace the baked-in `STDIN_FILENO` /
  `STDOUT_FILENO` with an injectable byte source/sink, and replace local
  `termios` raw-mode + `TIOCGWINSZ` with **telnet IAC negotiation** (ECHO,
  SGA, NAWS for window size) over the socket — or assume a raw client.
- And for *multiple* concurrent TUIs, **relax the `s_active` singleton** and
  move the process-global `RawMode` termios state to per-instance state (the
  socket path doesn't touch local termios at all, so it's a separate
  transport-mode `RawMode`).
- This touches the **host-agnostic `Tui` plugin** (per CLAUDE.md it must stay
  zero-dependency on qorejs core), so the transport abstraction has to live as
  a clean interface in `src/tui/`, not a qorejs-specific hook. Biggest design
  surface of the four.

## Recommendation / sequencing

A → B → C are a natural, low-risk progression that already fits the
"add only what JS lacks" design principle and reuse the Worker/EventTracker
machinery. **D is a real refactor** of the standalone TUI module and should be
its own milestone (likely a `v0.11` "TUI transport abstraction") only if a
remote/multiplexed TUI is genuinely wanted — a socket *REPL* (C) covers most
"connect in and poke at it" needs without it.

## Verification (when/if implemented)

- **A**: `echo '1+1' | ./build/qorejs -i` prints `2`; interactive Ctrl-D exits 0.
- **B**: a tiny throwaway host linking the bindings lib, `engine.evaluate`,
  confirm host event loop keeps running after script (no auto-quit).
- **C**: `./build/qorejs examples/console-server.js &` then
  `nc localhost <port>`, type `QSysInfo.kernelVersion()`, see output; open two
  `nc` sessions, confirm independent state (separate engines).
- **D**: telnet in, observe a rendered `Tui` screen; resize client, confirm
  NAWS-driven re-layout; two simultaneous clients render independently.
