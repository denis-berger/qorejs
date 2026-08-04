# RTT terminal — a two-pane J-Link/RTT client on `Qore.JLink`

> **Status: DONE (2026-08-03).** All five rungs landed and were validated on an
> nRF52840 over SWD — the native backend drove a live Zephyr shell (`kernel
> version` → `Zephyr version 4.4.1`) and the TCP backend is covered headless.
> Adds one dlopen'd binding plugin (`Qore.JLink`, SEGGER RTT over a
> runtime-loaded `libjlinkarm.so` with a TCP/openocd fallback) and one example
> TUI (`examples/rtt-tui.js` + `.qml`) that puts a device's log stream and its
> interactive shell in two panes of one terminal. Motivated by a real Zephyr
> target; sibling of `plans/hierarchical-cli.md` (the shell pane is a
> `lib/cli-tui.qml` relative) and `plans/qml-logging.md` (the log pane is
> `LogView` fed by `Log.inject`).
>
> **Corrections found while executing** (the design below is otherwise as
> shipped; these four are the places it was wrong):
>
> 1. **§The ABI header is wrong about aliases.** `RTTERMINAL_Control/Read/Write`
>    exist ONLY as `JLINK_*` in V9.24.1 — there is no `JLINKARM_RTTERMINAL_*`.
>    Every other named function carries both prefixes. The resolver therefore
>    tries both prefixes PER SYMBOL rather than picking one globally.
> 2. **§D3's "first hit wins" is under-specified.** An explicitly named path
>    (`libraryPath` / `$QOREJS_JLINK_LIB`) is *authoritative*: if it fails to
>    load the search stops there. Otherwise a machine that has `/opt/SEGGER`
>    installed silently binds a different library than the one asked for — and
>    the library-absent test passes for the wrong reason.
> 3. **`LogView` has a fifth property the plan omits**, `originFilter`,
>    defaulting to `Log.origin`. Inert in a single-engine host, but the example
>    sets it to `""` explicitly so enabling origin tracking can never silently
>    hide every injected record.
> 4. **Open question 2 is ANSWERED.** openocd's shipped manual: *"Channels are
>    exposed via raw TCP/IP connections. One or more RTT servers can be assigned
>    to each channel to make them accessible to an unlimited number of TCP/IP
>    connections."* Raw byte pipe, no framing, multiple clients per channel. The
>    one real constraint: a server writes socket input to the down channel
>    matching its OWN index, so `channel(0, 1)` is not expressible over TCP.
>
> **Three things the plan did not anticipate**, each found by building it rather
> than by review:
>
> - **Zephyr's RTT output is ANSI-coloured on both channels**
>   (`CONFIG_LOG_BACKEND_SHOW_COLOR` defaults on; the shell emits cursor moves).
>   A Tui `Label` renders cells, not a terminal, so escapes must be stripped
>   before the `<err>`/`<wrn>` level sniff — otherwise the panes show garbage and
>   every record reads as `dbg`.
> - **The device echoes what it receives**, so the prompt must not echo locally
>   or every command appears twice.
> - **`Screen` has no `log()`** — that is an `InlineRegion` method, and §The TUI
>   assumed the `cli-tui.qml` transcript could be reused. The shell pane keeps
>   its own capped `shellRows` array plus a Repeater instead.
>
> Also deliberately omitted from the landing, both for the same reason (SEGGER
> struct layouts this plugin refuses to guess): `channels()`/`GetDesc` (open
> question 1, as recommended) **and** a caller-supplied `rttControlBlock`, which
> would need the `RttStart` struct. `Control(Start, nullptr)` auto-searches, so
> the native backend ships with zero struct exposure.

Embedded targets with no spare UART talk over SEGGER RTT: a ring buffer in
target RAM that a debug probe reads without stopping the CPU. RTT has many
channels, and Zephyr can put its shell on channel 0 (up + down) and its log
backend on channel 1 (up only) — `CONFIG_SHELL_BACKEND_RTT_BUFFER=0`,
`CONFIG_LOG_BACKEND_RTT_BUFFER=1`, `CONFIG_SHELL_LOG_BACKEND=n`. That split is
exactly a two-pane terminal, and no host tool presents it as one:
`JLinkRTTViewer` is interactive on channel 0 only (channel 1 is a log *sink*),
and `cargo-embed`'s tabbed RTT TUI has no ELF-path key and expects a Cargo
project. The state of the art is `openocd rtt server start 9090 0` +
`rtt server start 9091 1` + tmux + two `nc`.

qorejs is one binding away from being the right client. This plan adds that
binding and the example that proves it.

## What the codebase already gives us

Almost all of the UI. The work is the transport.

- **`lib/log-view/LogView.qml`** — a level-colored, filterable, auto-tailing
  `ScrollView` over the `Log` ring (`LogView.qml:18-112`). `follow`,
  `minLevel`, `categoryFilter`, `showTime` are already properties. The log pane
  is this widget with nothing added.
- **`Log.inject(rec)`** (`lib/log/log-singleton.h:74`) — puts a record that did
  *not* originate here into the ring, backends and chain. This is the seam:
  RTT line → `Log.inject({level, category:"rtt", msg})` → `LogView` renders it
  with filtering and coloring for free. Built for `--remote-state`; fits
  unchanged.
- **`lib/cli-tui.qml`** — the production shell pane: `Input` + prompt in an
  `Hbox`, history on `onUpPressed`/`onDownPressed` (`:126-145`), Tab completion
  with column listing (`:149-207`), `Ctrl-D`/`onInterrupted` teardown
  (`:103-107`), output echoed line-by-line. `examples/tui/tui-prompt.qml` is
  the 62-line minimal version of the same shape.
- **Two-pane layout** — `examples/tui/live-editor/main.qml:32-62` is a real
  split (`Hbox`, `Tui.fillWidth`/`flexGrow`, a `Label { text: "│" }` divider,
  a status bar). Scroll widgets clip internally when given a bounded axis
  (`docs/tui/07-scrolling-and-clipping.md:97-123`), so header/log/shell stacks
  without a wrapper.
- **The plugin architecture** — `docs/internals/03-plugins.md:93-110` is a
  five-step checklist; `lib/qt-bindings/serial/` is the named template. The
  loader (`lib/qore-runtime/native-bindings.cpp:64-138`) matches `Qore/<Seg>`
  case-insensitively, so `jlink` → `Qore/JLink` needs no mapping, and
  `tests/run-tests.sh:19-47` honours `// requires: jlink` with no runner change.
- **Async lifetime** — `EventTracker` retain/release + `GcPin`
  (`lib/qore-core/gc-pin.h`), exactly as `serial/js-serial-port.cpp:30,47-64`.

What is genuinely missing: nothing in the tree polls a device. `QSerialPort`
gets `readyRead` from Qt. RTT has no readiness signal — `RTTERMINAL_Read`
returns bytes-available-now. The poll loop is new ground.

## Design decisions

### D1 — one JS type, a `transport` option, two internal backends

The TUI must not know which transport it is on. So the JS surface is a single
`RttSession`; the split lives behind an internal abstract `RttBackend`
(a plain `QObject`, no `QML_NAMED_ELEMENT`, never crosses into JS) with
`JLinkBackend` and `TcpBackend` subclasses. This is not cosmetic: the J-Link
backend needs a `QTimer` poll loop and the TCP backend must not have one
(`QTcpSocket::readyRead` is free). An `if` inside the session would put a
timer in the wrong object.

### D2 — per-channel objects, not a channel argument

`session.channel(up, down = -1)` vends an idempotent `RttChannel`
(`QML_ANONYMOUS`) carrying its own `dataReceived(QByteArray)` /
`textReceived(QString)` and a `write()` that already knows its down-channel.
A channel-argument signal makes every handler start with `if (ch !== 1) return;`
and forces the QML panes to repeat channel numbers. With per-channel objects
the panes bind directly:

```qml
Connections { target: session.channel(1); function onDataReceived(d) { … } }
```

`down < 0` means read-only — the log channel. Channels survive a fatal error
and re-bind on reopen, so the TUI keeps its scrollback across an unplug.

### D3 — dlopen, never link

`libjlinkarm.so` is proprietary, user-installed, and lives in a versioned
directory (`/opt/SEGGER/JLink_V924a/`). `find_library` would bake a
build-machine path into the `.so` — fatal for a Buildroot image and for any
user on a different J-Link version. `find_package(... REQUIRED)` hard-fails
when absent, and the tree's only non-Qt precedent (Yoga, `CMakeLists.txt:87-88`)
does not degrade. So: **no build-time dependency at all**.
`target_link_libraries` is `qore-core Qt6::Core Qt6::Qml Qt6::Network` —
Network only for the TCP transport. `QOREJS_BUILD_JLINK` defaults `ON`
precisely because the build cannot fail; absence is a runtime fact.

Runtime search order, first hit wins: explicit `libraryPath` option →
`$QOREJS_JLINK_LIB` (full path) → `$SEGGER_JLINK_PATH`/`$JLINK_PATH` (dir) →
`QLibrary("jlinkarm")` (honours `ld.so.conf`, covers the `.deb` install) →
glob `/opt/SEGGER/JLink*/libjlinkarm.so` sorted descending → `/usr/lib`,
`/usr/local/lib`. The bound path is readable as `jlinkLibraryPath()` so the
status bar can show it.

### D4 — never throw when the library is absent

`new RttSession()` always succeeds. `jlinkAvailable()` returns `false`,
`jlinkLibraryPath()` returns `""`, and `open({transport:'jlink'})` returns
`false` with an `errorString` naming the paths tried. The TUI starts anyway
and says *"J-Link tools not found — use `--tcp`"*. `transport: "auto"` picks
jlink when available, tcp when `host`/`ports` were given.

### D5 — the log pane goes through `Log.inject`, not a bespoke widget

Bytes from the RTT log channel are split into lines in JS, level-sniffed from
Zephyr's `<err>`/`<wrn>`/`<inf>`/`<dbg>` prefix, and injected. `LogView` then
does filtering, coloring, timestamps and follow with zero new UI code. Cost:
the process-wide 4096-record ring cap, and `LogView.refresh()` being O(ring)
per `Log.logged` with one `Label` per record (`LogView.qml:62-111`). At Zephyr
log rates that is fine; a firehose is a known scaling item (§Open questions).

### D6 — SEGGER's stdout must be muzzled

`libjlinkarm` prints diagnostics to stdout by default, and a TUI shares that
fd with its own escape sequences. Installing `JLINKARM_SetErrorOutHandler` /
`SetWarnOutHandler` to forward into `qWarning()` is a **correctness**
requirement, not a nicety; `SetLogFile("/dev/null")` is the fallback.

## The plugin API

`lib/qt-bindings/jlink/`, URI `Qore.JLink`, JS door `require('qore:jlink')`.

`RttSession` (`QML_NAMED_ELEMENT`): properties `transport`, `connected`,
`errorString`, `pollInterval`, `libraryPath` (all NOTIFY-backed);
`Q_ENUM`s `Transport { Auto, JLink, Tcp }` and `Interface { JTAG, SWD }`;
`Q_INVOKABLE bool open(const QVariantMap&)`, `void close()`,
`RttChannel* channel(int up, int down = -1)`, plus the non-throwing probes
`jlinkAvailable()`, `jlinkLibraryPath()`, `jlinkVersion()`. Signals `opened()`,
`closed()`, `error(QString)` (fatal), `warning(QString)` (transient).

`RttChannel` (`QML_ANONYMOUS`): `up`, `down`, `name`;
`Q_INVOKABLE qint64 write(const QJSValue&)` — **one** arity-1 method doing its
own type dispatch, not a `QString`/`QByteArray` overload pair (quirk #11) —
plus `writeLine(QString)` as a distinct *name*; signals
`dataReceived(QByteArray)` and `textReceived(QString)`.

```js
const { RttSession } = require('qore:jlink');
const s = new RttSession();
const ok = s.open(useTcp
    ? { transport: 'tcp', host: '127.0.0.1', ports: { 0: 9090, 1: 9091 } }
    : { transport: 'jlink', device: 'NRF52840_XXAA', interface: 'swd', speed: 4000 });
if (!ok) { console.error('rtt:', s.errorString); exit(1); }

const log   = s.channel(1);      // up-only  -> Log.inject -> LogView
const shell = s.channel(0, 0);   // up+down  -> the prompt pane
log.textReceived.connect(feedLogPane);
shell.textReceived.connect(feedShellPane);
onUserEnter = line => shell.writeLine(line);
```

Only the `open()` argument mentions a transport.

## Polling and lifetime

The timer lives in `JLinkBackend` alone. Adaptive ladder: start at
`pollInterval` (default 10 ms, clamped [1, 1000]); any tick that returned bytes
resets to the floor; ~20 consecutive empty ticks double the interval up to a
100 ms ceiling; any `write()` resets to the floor immediately so a keystroke
echoes fast. That is ~10 wakeups/s idle, ~100/s under traffic — matched to what
the TUI can repaint.

One tick iterates registered up-channels, reading into a stack `char buf[4096]`
and repeating for that channel while the return equals the buffer size (a busy
channel drains in one tick), capped at 16 iterations so a firehose cannot
starve the event loop. Each read emits one signal pair; no cross-tick
coalescing — the panes append incrementally.

**UTF-8 across chunk boundaries**: a multi-byte sequence can split across two
reads. Each channel keeps a `QByteArray m_pending` holding a trailing
incomplete sequence and prepends it next tick. `dataReceived` carries raw bytes
as read; `textReceived` only complete sequences. Without this a non-ASCII log
line shows replacement characters.

**Tracker + pin**, exactly `serial/js-serial-port.cpp:47-64`: `retainTracker()`
+ `m_gcPin.pin(this)` on successful `open()`; release + unpin in `close()`, in
the fatal-error path, and in the destructor. `s_tracker` is
`static thread_local` and null under `qoreml`/`qml` (the entrypoint is never
called), so retain/release are no-ops there — but the pin is unconditional,
because GC ownership matters in every host. `RttChannel`s are QObject children
with `CppOwnership`, so the session's pin keeps the tree alive and a JS closure
holding only `shell` cannot be collected. All polling and all emission stay on
the owning thread (quirk #22); no `QThread`.

**Failure.** A negative `RTTERMINAL_Read` increments a consecutive-error count
and emits `warning()` — transient USB hiccups are real. Three in a row, or
`IsConnected()`/`IsOpen()` returning 0, is fatal: stop the timer, best-effort
`Control(Stop)` + `Close()`, emit `error()` then `closed()`, flip `connected`,
release, unpin. TCP maps `errorOccurred`/`disconnected` onto the same path, so
the TUI's error handling is transport-agnostic.

## The ABI header

`lib/qt-bindings/jlink/jlink-abi.h` declares the interface from scratch — no
SEGGER header, SDK or source is used, the same posture as the widely
distributed `pylink` bindings. Function-pointer typedefs only (nothing
`extern`), plus `enum RttCmd { Start=0, Stop=1, GetDesc=2, GetNumBuf=3,
GetStat=4 }` and `#pragma pack(push,4)` structs `RttStart`, `RttBufDesc`,
`RttStatus`. `jlink-api.{h,cpp}` holds the `JLinkApi` singleton that resolves
them.

Verified present in `/opt/SEGGER/JLink_V924a/libjlinkarm.so` via `nm -D`:
`JLINK_RTTERMINAL_Control/Read/Write` and `JLINKARM_Open/OpenEx/Close/
ExecCommand/TIF_Select/Connect/SetSpeed/IsOpen/IsConnected/EMU_GetNumDevices/
EMU_SelectByUSBSN/GetDLLVersion/SetErrorOutHandler/SetWarnOutHandler/
SetLogFile` (both `JLINK_*` and `JLINKARM_*` aliases exist).

Assumptions, each with its defence:

- **`OpenEx` returns `const char*`, NULL on success.** Older DLLs returned
  `void`, where the return register holds garbage. So `IsOpen()` is the
  authoritative success test either way; the string is read *only* for the
  error message, only when `GetDLLVersion() >= 50000`, non-null, and
  `strnlen(p, 256) < 256`.
- **Control struct layouts** — the only place a wrong guess corrupts memory.
  Never pass a bare struct: `memcpy` into an `alignas(8) quint8 raw[128] = {}`
  scratch buffer, hand `raw` to `Control()`, `memcpy` back. A larger real
  struct writes into our slack. And `Start` is called with `nullptr`
  (auto-search) whenever `rttControlBlock == 0`, the common case, which dodges
  the struct entirely.
- **`Read`/`Write` are `(U32, char*, U32)` returning bytes-or-negative.** A
  return `> bufSize` is treated as fatal ABI drift — never index past the
  buffer.
- **`TIF_Select` 0=JTAG, 1=SWD**; documented, and `ExecCommand` is the escape.
- **Plain C calling convention** — Linux ELF only; a Windows port needs a
  `__stdcall` review.

Load-time validation: `QLibrary::load()`; resolve the *required* set
(`OpenEx, Close, IsOpen, ExecCommand, TIF_Select, Connect,
RTTERMINAL_Control/Read/Write`) with the missing symbol named on failure;
nullptr-check the *optional* set at each call site; read `GetDLLVersion()` and
warn below 6.00, refuse below 5.00 as untested; install the out-handlers (D6).
`JLinkApi` is a process-wide singleton — libjlinkarm holds one global probe
connection with no handle parameter, so a second concurrent jlink-transport
`open()` returns `false` with *"a J-Link session is already open"*.

## Licensing posture

No SEGGER material is copied or redistributed; nothing is linked at build time.
The library is located and opened at runtime from the user's own installation,
under whatever licence SEGGER granted them, and the plugin builds and its TCP
transport works fully on a machine that has never seen SEGGER software. The
plugin header carries a one-line note that J-Link software is licensed
separately and is typically restricted to genuine SEGGER hardware.

## The TUI — `examples/rtt-tui.js` + `.qml`

One `Screen` root (a `Screen` and an `InlineRegion` cannot both own the
controlling terminal in one process —
`docs/tui/13-running-and-testing.md:30-40`), a `Vbox` of: status bar
(`Label` — transport, bound library path or host:port, device, connected
state), `LogView` with `Tui.flexGrow: 1`, a `"─"` divider, a bounded shell pane
(`ScrollView` of the shell channel's echo), and the prompt `Hbox` of
`Label { text: "> " }` + `Input`. Keys: `Enter` → `shell.writeLine`, `Up`/`Down`
history, `Ctrl-L` clear, `F2` toggle `LogView.follow`, `Ctrl-D`/`onInterrupted`
→ `Qt.exit(0)`. `Log.muteChain(true)` at startup — otherwise the implicit
stderr sink smears the alt-screen (`examples/tui/tui-logview.qml:39`).

Flags via `QCommandLineParser` (`docs/qorejs/09-cli-args.md`): `--tcp`,
`--host`, `--log-port`, `--shell-port`, `--device`, `--speed`, `--interface`,
`--log-channel` (default 1), `--shell-channel` (default 0). JS launches the QML
with `Qt.createComponent("file://" + __dirname + "/rtt-tui.qml")` and needs the
event-loop pin idiom (`lib/cli.js:1645-1651`) — a JS-launched TUI holds no
tracker refcount. Here the open `RttSession` supplies one, but the pin stays as
belt-and-braces for the pre-connect state.

## Rungs

Each lands independently, in order.

0. **Skeleton plugin** — dir, CMake, entrypoint, `RttSession` with only
   `jlinkAvailable()`/`jlinkLibraryPath()`/`jlinkVersion()`; `JLinkApi`
   resolver + search paths. `tests/test-jlink.js` asserts the loader and the
   library-absent path. *~0.5 day.* Proves D3/D4 before any transport exists.
1. **TCP backend + channels** — `RttBackend`, `TcpBackend`, `RttChannel`,
   tracker/pin lifetime. Fully testable against a locally-spawned fake server.
   *~1 day.*
2. **The TUI** — `examples/rtt-tui.js` + `.qml`, TCP only. At this point it
   already replaces tmux + two `nc` against openocd. *~1 day.*
3. **J-Link backend** — `jlink-abi.h`, `JLinkBackend`, poll loop, adaptive
   interval, error escalation, out-handlers. *~1–1.5 days.* First rung that
   needs hardware to validate.
4. **Docs** — `docs/internals/03-plugins.md` list + inventory,
   `docs/qorejs/04-modules.md`, `docs/qorejs/06-qore-namespace.md`,
   `examples/README.md`, the `{network,sql,dbus,serial}` enumeration in
   `CLAUDE.md`. *~0.5 day.*

**Stop-line:** rungs 0–2 are the worthwhile core and need no probe. 3 is the
payoff but is the only rung carrying real ABI risk.

## Files

**Create** — `lib/qt-bindings/jlink/{CMakeLists.txt, jlink-entrypoint.cpp,
jlink-abi.h, jlink-api.{h,cpp}, rtt-backend.h, rtt-backend-jlink.{h,cpp},
rtt-backend-tcp.{h,cpp}, js-rtt-session.{h,cpp}, js-rtt-channel.{h,cpp}}`;
`tests/test-jlink.js`; `examples/rtt-tui.js`; `examples/rtt-tui.qml`.

**Modify** — `CMakeLists.txt` (the `QOREJS_BUILD_JLINK` option beside
`QOREJS_BUILD_SERIAL` at `:57`; extend the `Network` component condition at
`:64`; guarded `add_subdirectory` after the serial block at `:133`);
`buildroot/package/qorejs/{Config.in,qorejs.mk}` (`default n`, with a help note
that `libjlinkarm.so` is not packaged by Buildroot); the docs listed in rung 4.

`js-rtt-session.cpp` will exceed the "a wrapper > ~30 lines means something is
off" convention (`CLAUDE.md:323-324`). That is intentional and precedented by
`JsHttpServer` — this binds a *protocol*, not a Qt class. The convention is
honoured by keeping `js-rtt-channel.cpp` genuinely thin and all transport logic
behind `RttBackend`, so no file is both thick and unprecedented.

## Verification

- `cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build -j`
  on a machine with **no** SEGGER software installed — must succeed.
  `ldd build/qml/Qore/JLink/*.so` must show no `libjlinkarm`.
- `tests/run-tests.sh` green. `tests/test-jlink.js` (`// requires: jlink`,
  synchronous-only `lib/test.js`, so async assertions follow the
  `tests/test-serial-port.js` raw-callback shape) covers, with no hardware:
  1. `require('qore:jlink')` resolves, `RttSession` is a constructor, enums
     surface (`RttSession.Tcp === 2`) — proves `newQMetaObject` enum passthrough.
  2. `QOREJS_JLINK_LIB=/nonexistent` → `jlinkAvailable() === false`,
     construction still succeeds, `open({transport:'jlink'})` returns `false`
     with a non-empty `errorString`, no throw, exit 0. The path CI always runs.
  3. **TCP against a fake server** — two `QTcpServer`s from `require('qore:network')`
     on ephemeral ports in the same script (no external binary needed, unlike
     the `socat` trick in `test-serial-port.js`): bytes arrive on the right
     channel and only that one; `writeLine` reaches the server byte-exact; a
     chunk split mid-UTF-8 across two writes reassembles correctly (the only
     way to test the `m_pending` logic without hardware); closing the server
     fires `error` then `closed`.
  4. **Tracker**: after a TCP `open()` with no pending timers the process must
     not exit; after `close()` it must exit 0 on its own.
  5. **GcPin**: hold only the `RttChannel`, drop the `RttSession` reference,
     `gc()`, assert data still arrives — the failure `gc-pin.h:1-25` documents.
  6. Negative paths: `open({})`, `open({transport:'nonsense'})`, double `open()`,
     `write()` before open (returns -1, no crash), `pollInterval = 0` clamps to
     1, double `close()`.
- **Manual, TCP** — `openocd -f interface/jlink.cfg -f target/nrf52.cfg` with
  `rtt setup 0x20000000 0x40000 "SEGGER RTT"; rtt start; rtt server start 9090 0;
  rtt server start 9091 1`, then `./build/qorejs examples/rtt-tui.js --tcp`.
  Zephyr shell responds in the prompt pane; `log` output lands in `LogView`.
- **Manual, native** — same board, probe attached, no openocd:
  `./build/qorejs examples/rtt-tui.js --device NRF52840_XXAA --speed 4000`.
  Then unplug the probe mid-session and confirm `error` → status bar, panes
  retain scrollback, replug + reconnect re-binds the same channels.
- **Headless** — `QOREJS_TTY=buffer` + `ttySendInput`/`inspect()`
  (`examples/tui-replay.js`) over the TCP transport gives an automatable
  end-to-end pane test.

## V4 quirks in scope

- **#11** (no integer type; same-arity overloads collapse) — `write` is one
  `QJSValue` method, `writeLine` is a separate name.
- **#16** (only `Q_INVOKABLE`/slots/`Q_PROPERTY` dispatch) — every method
  re-declared, as `serial/js-serial-port.h:70-71` notes.
- **#21** (`newQObject` singletons don't surface enums) — inapplicable here;
  `RttSession` goes through `newQMetaObject`. But `RttChannel` is anonymous and
  does not inherit `RttSession`, so any enum it needs must be mirrored (#1).
- **#22** (tracker is per-thread) — all polling and emission stay on the owning
  thread; a worker-thread poller must never touch `s_tracker`.
- **#10** (`QVariantList` isn't `Array.isArray`) — iterate by `.length`.
- **#2** (no `async`/`await`) — `.then()` chains only in the example.
- `QByteArray` auto-converts to `ArrayBuffer` for `dataReceived`.

## Open questions

1. **Control-struct layouts are unverifiable without a probe.** Mitigated by
   the oversized scratch buffer and by `Start(nullptr)`, but `GetDesc` is
   genuinely speculative. **Recommendation: omit `channels()` from the first
   landing** — the two-pane TUI does not need buffer descriptors, and shipping
   an unvalidated struct read is the single largest risk in the plan.
2. **openocd's `rtt server` wire format** is asserted to be a raw bidirectional
   byte pipe per channel. Confirm before the TCP transport is advertised as a
   first-class equal — does it prepend anything, and does it accept
   down-channel bytes on the same socket?
3. **Process-global DLL state.** libjlinkarm has one global connection and no
   handle parameter, so `RttSession` is effectively a singleton on the jlink
   transport, and a session inside a qorejs worker would corrupt it. Enforced
   by the guard, but it is an API wart to document.
4. **Poll latency vs event-loop fairness.** Each `RTTERMINAL_Read` USB
   round-trip blocks TUI repaint on the main thread — usually ~1 ms, but a
   probe hiccup can block for tens of ms. Acceptable for v1; a worker-thread
   poller is the known escalation, gated by quirk #22.
5. **Is muzzling `SetErrorOutHandler`/`SetWarnOutHandler` + `SetLogFile`
   sufficient** to keep libjlinkarm off the TUI's stdout, or does the example
   need an alternate fd?
6. **`LogView` at RTT rates.** `refresh()` is O(ring) per `Log.logged` with one
   `Label` per record and no virtualization (`LogView.qml:62-111`), over a
   process-wide 4096 cap. Fine for Zephyr logging; a `--raw` firehose would
   need windowing. Overlaps `plans/tui-scaling.md`.
7. **Double emission** of `dataReceived` + `textReceived` doubles the V4 hop on
   a hot channel. Cheap fix if it bites: gate on `isSignalConnected`.
8. **Naming.** `RttSession` is transport-neutral and matches the
   backend-agnostic goal, but the module is `Qore.JLink` for discoverability —
   a type whose name does not match its module. Confirm before it becomes API.

## Related

- `plans/hierarchical-cli.md` — the shell pane is a sibling of
  `lib/cli-tui.qml`; a future rung could host a `cli` core over RTT so the
  device's shell and a local command tree share one prompt.
- `plans/qml-logging.md` — the log pane rides `Log.inject`, the same seam
  `--remote-state` uses (§6.4 there).
- `plans/tui-scaling.md` — the `LogView` throughput question (§Open questions 6).
- `plans/tui-additional-widgets.md` — a tabbed multi-channel view (the
  `cargo-embed` shape) is the natural rung 5, and wants a real tab widget.
