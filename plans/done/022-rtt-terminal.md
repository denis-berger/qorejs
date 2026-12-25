# RTT terminal — a two-pane J-Link/RTT client on `Qore.JLink`

> **Status: DONE (2026-08-03).** All five rungs landed and were validated on an
> nRF52840 over SWD — the native backend drove a live Zephyr shell (`kernel
> version` → `Zephyr version 4.4.1`) and the TCP backend is covered headless.
> Adds one dlopen'd binding plugin (`Qore.JLink`, SEGGER RTT over a
> runtime-loaded `libjlinkarm.so` with a TCP/openocd fallback) and one example
> TUI (`examples/rtt-tui.js` + `.qml`) that puts a device's log stream and its
> interactive shell in two panes of one terminal. Motivated by a real Zephyr
> target; sibling of `plans/018-hierarchical-cli.md` (the shell pane is a
> `lib/cli-tui.qml` relative) and `plans/done/010-qml-logging.md` (the log pane is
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
   need windowing. Overlaps `plans/008-tui-scaling.md`.
7. **Double emission** of `dataReceived` + `textReceived` doubles the V4 hop on
   a hot channel. Cheap fix if it bites: gate on `isSignalConnected`.
8. **Naming.** `RttSession` is transport-neutral and matches the
   backend-agnostic goal, but the module is `Qore.JLink` for discoverability —
   a type whose name does not match its module. Confirm before it becomes API.

## Related

- `plans/018-hierarchical-cli.md` — the shell pane is a sibling of
  `lib/cli-tui.qml`; a future rung could host a `cli` core over RTT so the
  device's shell and a local command tree share one prompt.
- `plans/done/010-qml-logging.md` — the log pane rides `Log.inject`, the same seam
  `--remote-state` uses (§6.4 there).
- `plans/008-tui-scaling.md` — the `LogView` throughput question (§Open questions 6).
- `plans/006-tui-additional-widgets.md` — a tabbed multi-channel view (the
  `cargo-embed` shape) is the natural rung 5, and wants a real tab widget.


## Status record (moved from CLAUDE.md, 2026-10-04)

Verbatim copy of the CLAUDE.md "Open topics" entry, moved here to keep
CLAUDE.md short. CLAUDE.md keeps a short summary + the rules that bind new code.

- **RTT terminal** — `plans/done/022-rtt-terminal.md`: **DONE (2026-08-03), all five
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
  **The `rtt` CLI LANDED (2026-08-04, `plans/023-rtt-cli.md`, all three rungs):**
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
  second `InlineRegion`); the fix is `plans/done/019-tui-from-repl.md`'s mechanism minus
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
