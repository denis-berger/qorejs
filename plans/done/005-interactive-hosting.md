# Interactive hosting: REPL, embedded console-over-transport, multiple engines

> **Status: mostly landed.** Of the original four shapes (A REPL, B embed,
> C socket console, D TUI-over-transport), A and B are DONE, C's samples are
> DONE, and D was split into its own design docs. This file now tracks only the
> two live remainders. The full feasibility analysis and landing notes were
> trimmed 2026-07-02 (see git history of this file); the durable results live
> in CLAUDE.md (REPL section, architecture decisions, quirks #22/#33).

## What landed (pointers only)

- **A — CLI REPL**: `qorejs -i` over the shared `Repl` core
  (`lib/qore-runtime/repl.*`). Two front-ends: Tui (`app/qorejs/repl-tui.qml` —
  editing, history, Ctrl-R, TAB completion, signature help) and cooked-mode
  (`app/qorejs/repl-mode.*`, the piped/non-TTY fallback). Tests:
  `tests/test-repl.sh`, `tests/test-repl-tui.sh`. See CLAUDE.md "Three script
  modes" for the full feature record.
- **B — embed in an existing Qt app**: `installRuntimeOn(engine, tracker, opts)`
  in `lib/qore-runtime` (+ `makeRuntime` CLI wrapper); same-thread multi-engine
  works with ONE shared `EventTracker` per thread (quirk #22). Examples:
  `examples/embed/shared-tracker.cpp`, `examples/embed/repl-window.cpp`. Tests:
  `tests/test-shared-tracker.sh`, `tests/test-embed-gui.sh`.
- **C — socket REPL (samples)**: `examples/telnet-repl.js` (JS, over
  `require('qore:network')`) and `examples/embed/console-server.cpp` (C++ host)
  — both drive `repl.evaluateLogged` (per-eval console capture over the
  socket). One shared engine → shared state across connections. Tests:
  `tests/test-telnet-repl.js`, `tests/test-console-server.js`.
- **D — local half**: the Tui REPL front-end (part of A) plus the modal-TUI
  design in `plans/done/019-tui-from-repl.md`.

## Remainder 1 — C's production shape: per-connection engine isolation — LANDED

**Resolved in favour of shape B (same-thread multi-engine), 2026-07-27.** Both
samples now give every connection its own engine over the ONE process tracker:
`examples/telnet-repl.js` via the new JS `Session` primitive
(`lib/qore-runtime/session.{h,cpp}`, see `plans/011-tui-terminal-abstraction.md`
§7.3), `examples/embed/console-server.cpp` by calling `installRuntimeOn` per
`ConsoleSession` — the C++ shape an embedder copies. A global set on one `nc`
session is invisible on the other, and killing one leaves the other usable
(`tests/test-telnet-repl-isolation.js`, `tests/test-console-server.js`).
Thread-per-connection stays deferred: it is the same infrastructure `020-wui.md`
§9.6a parks, and nothing has measurably stalled the loop yet.

The original sketch, kept for the threaded variant when it is needed:

- `TcpServer.listen()`, and **per connection** a worker thread with its own
  `QQmlEngine` + `EventTracker` + `QEventLoop` — reuse the
  `lib/qore-runtime/worker.cpp` pattern (engine constructed *inside* the thread's
  started-lambda, quirk #24; tracker is `thread_local`, quirk #22). Socket
  `readyRead` → accumulate → `evaluate` → write result back.
- Same-thread multi-engine is also supported (shape B) as long as engines
  share one tracker; per-connection threads are preferred here for state
  isolation and a per-connection blocking eval loop.
- **Security: this is remote code execution by design.** Plaintext, no auth.
  Only a debug/maintenance console on a trusted embedded LAN; default-bind
  `127.0.0.1`, ideally gate behind a token / Unix socket / SSH tunnel.

Verification: two simultaneous `nc` sessions get independent state (a global
set in one is invisible in the other); killing one connection doesn't disturb
the other.

## Remainder 2 — D's remote/multiplexed half

Designed elsewhere; this doc just records the join:

- **Enabler**: `plans/011-tui-terminal-abstraction.md` — detach Screen from fd 0/1
  (`TuiAnsiTty`/`TuiTerminal`), relax the `s_active` singleton, per-instance
  raw-mode/restore, telnet IAC / NAWS for the socket case.
- **Remote axis**: `plans/009-tui-remote.md` (state seam / scene seam / cell relay).
- **Local axis**: `plans/done/019-tui-from-repl.md` (modal TUI from the REPL prompt).

A socket *REPL* (Remainder 1) covers most "connect in and poke at it" needs
without any of this; the TUI-over-transport refactor is its own milestone only
if a remote/multiplexed TUI is genuinely wanted.

**Telnet IAC transport LANDED (2026-10-04).** A stock `telnet`/`nc` client can
connect to `qorejs --serve app.qml tcp://host:port` and get the served Screen.
All of it lives in `lib/tui`; the host is untouched:

- `TelnetTty` (`lib/tui/terminal/telnet-ansi-tty.h`) — `TuiAnsiTty` over a
  `QIODevice` speaking RFC 854: offers `WILL ECHO`, `WILL SGA`, `DO NAWS`,
  `DO TTYPE` lazily (first inbound byte, first write, or a 1.5 s fallback — never
  in the ctor, the socket may still be connecting); NAWS sets the size and
  readies the first frame; TTYPE maps `TERM` to a colour tier; refuses unasked
  options (`WONT`/`DONT`), never answers a refusal (no loops); doubles payload
  `0xFF`; holds a truncated IAC tail for the next read; `stop()` sends
  `WONT ECHO`/`WONT SGA` before the restore sequence. Clients that never answer
  `DO NAWS` render at 80×24 after the fallback.
- `AutoTty` (`auto-ansi-tty.h`) — the DEFAULT `ttyDevice` wrapper. First
  inbound byte `0xFF` ⇒ telnet; anything else ⇒ `StreamTty` (§7.1 frames are
  0x01–0x03). Silence for 1 s ⇒ telnet (a passive client like busybox
  `telnet` waits for the server; a qorejs peer always speaks first). One port
  serves both. AutoTty keeps reading the device itself and injects into the
  chosen tty: its `readyRead` slot was connected before the document existed,
  so it sits between `JsSession`'s log-attribution brackets — the inner tty's
  own reader (connected later, outside the brackets) would attribute key
  handlers' log records to the host.
- `Screen.ttyProtocol` — `"auto"` (default) | `"stream"` | `"telnet"`, an
  initial property beside `ttyDevice` to skip the sniff.

Why the decision lives in the tty and not the host: a host-side peek before
the Screen existed raced the device's `readyRead` — the buffered first bytes
were seen by nobody and stream clients hung.

Tests: `tests/tui/test-tui-telnet.sh` (loopback fixture, negotiation + NAWS
resize + keys), `tests/tui/test-serve-telnet.sh` (scripted telnet peer against
`--serve tcp://`). Checked by hand with `nc` and `busybox telnet`.


## Status record (moved from CLAUDE.md, 2026-10-04)

Verbatim copy of the CLAUDE.md "Open topics" entry, moved here to keep
CLAUDE.md short. CLAUDE.md keeps a short summary + the rules that bind new code.

- **Interactive hosting** — `plans/done/005-interactive-hosting.md`: A (CLI REPL) and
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
  both). D's telnet IAC transport LANDED 2026-10-04 (Remainder 2 above).
