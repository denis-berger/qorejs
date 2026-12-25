# Remote QML/TUI — distributed architecture design

> **Status (2026-10-09): screen seam (`--serve`/`--remote-ui`) and state seam
> (`--serve-state`/`--remote-state`) LANDED** — multi-client, TLS, auth,
> per-peer authz (`plans/021-remote-authz.md`), log channel, source serving
> (landing notes inline below and in the §10 table). Remaining: the rung-4
> scene seam (§9; open rows 10.17, 10.20), serve + local TUI at once (10.4),
> named `Device` modules, lazy subscription, reconnect delta-resync,
> protobuf for MCUs (§11). Rung-4 core decisions live in §9; the rung-5 core
> decisions (proxy synthesis §6.3, transport/wire §7, MVP slice §10) were
> decided 2026-07-16, backed by two probes (§5.2, §6.3).

A working document for running a QML/TUI app across a network. The central
realization (§2.1) is that there is **one mechanism, not a family of features**:
a single **distributed object graph** — every object has a *home* (the side that
owns its real state), and any cross-home reference becomes a transparent
streaming **proxy**. Visual objects (`Label`, `Vbox`) home on the renderer;
non-visual objects (`SystemInfo`, `Gpio`) home on the data owner. The various
"remote TUI" designs people reach for are not different protocols — they are
**home-placement policies** over this one graph (§2.2 maps them as a spectrum).
§3–§8 detail one policy — the **state seam** (client owns the document) — and §9
its dual, the **scene seam** (server owns the document). The same QML document
works across all of them with zero code changes.

## 1. Problem statement

A device (e.g., RPi CM4 running Buildroot) exposes hardware state — CPU
temperature, GPIO, system info. Today, you SSH in and run `qorejs app.qml`
to get a TUI. But sometimes you want the TUI on your laptop, talking to the
device over the network, without SSH.

The developer writes **one QML document**. For the state-seam cut it works
three ways:

```
$ qorejs app.qml                         # local: TUI + state on this machine
device$  qorejs --serve app.qml           # device serves state, no TUI
client$  qorejs --remote-ui device:4242   # client renders TUI, state from device
```

A separate concern (lower priority): MCU-class devices with no QML engine,
where the protocol talks directly to a nanopb endpoint. Not covered in depth;
see §11.

## 2. The unified model — and the spectrum it generates

### 2.1 Homed objects + transparent proxies

There is one primitive. A QML/TUI app is a tree of QObjects. Give the model two
properties and every "remote TUI" design falls out of it:

1. **Object homing** — every object has a *home*: the side that owns its real
   state and logic. A visual object homes on the **renderer** (that is where the
   terminal/pixels are); a non-visual device object homes on the **data owner**
   (that is where the hardware is).
2. **Transparent proxies** — when a parent/child link or a binding crosses the
   home boundary, the far side holds a **proxy**: a same-shaped object that
   streams property updates, relays signals, and forwards method calls (the §7
   protocol). The document's JS just reads/writes objects through whatever local
   handle it has — real or proxy — and never knows the difference.

The partition line is therefore always the **visual / non-visual** seam, and
each node is **real on its home side, a shadow-proxy on the other**. The *only*
thing that varies between designs is **where the document (the binding/JS engine)
runs**, because the engine needs a local handle for every object a binding
touches — so the document's side holds proxies for whatever it does not home:

| | document runs on | visual nodes | non-visual nodes |
|---|------------------|--------------|------------------|
| **state seam (§3–§8)** | client | real on client | **proxy on client** → real on server |
| **scene seam (§9)** | server | **shadow on server** → real on client | real on server |

"**The import is the seam**" (§3) is exactly this: `import Tui` assigns
home-on-renderer, `import Device` assigns home-on-data-owner. So the named
designs are not separate implementations — they are **home-placement +
document-location policies** over the single graph.

**Two physics-bound effects.** Location transparency breaks under latency and
missing capability at two spots. They are *not* symmetric scene-seam defects —
one is spectrum-wide, the other is narrow and usually empty:

- **Remote-logic latency (§9.4)** — *spectrum-wide, not a rung-4 leak.* Any
  remote logic adds a round-trip between a keystroke and its consequence. It is
  **worst at rung 2** (cells: even the echo of your own typing round-trips — the
  problem mosh exists to solve), **mitigable at rung 4** (the widget is real on
  the client, so it can echo edits/scroll/focus locally and notify the server
  async, mosh-style), and **absent at rung 5** (logic is local). So rung 4 is the
  *cure*, not the cause. The real rung-2↔rung-4 question is therefore wire
  efficiency, not latency (§2.2).
- **Measurement (§9.7)** — *rung-4-only, and empty under QML-only authoring.*
  Width-dependent text measure needs the real widget at the rendering home. This
  can only bite if the client renders a widget it lacks — i.e. a custom **C++**
  leaf that lives server-side but is not in the client's `Tui` module. If visual
  widgets are authored as base Tui types or QML compositions over them (the
  TuiQml twins), the client always has what it needs and the effect never fires.
  The lone residue (a custom C++ leaf) degrades to a cell-relay island (§9.7).

The rule: transparent by default, **explicit exactly where physics forbids
transparency** — which, in practice, is the small client-authoritative
interaction set, not measurement.

### 2.2 The wire-granularity spectrum

The home map also answers "how much crosses the wire." There are **two different
axes**, easy to conflate:

- The **rendering ladder** — how much work each *layer* does in one process:
  `TuiAnsiTty` (bytes) → `TuiTerminal` (cells) → `Screen` (scene graph). This is
  the subject of `plans/011-tui-terminal-abstraction.md`. It is *vertical* and
  local.
- The **wire-granularity axis** — how much *semantic content* crosses a network
  boundary. This is the axis that matters for "remote." It is *horizontal*.

Order the network cuts by how abstract the transmitted thing is — i.e. how far
*up* the rendering ladder you slice before sending the rest over the wire:

| Rung | What crosses the wire | Far (client) side does | Analogy |
|------|-----------------------|------------------------|---------|
| 1 | **ANSI bytes** | nothing — a dumb terminal | serial console / `ssh` |
| 2 | **cells** (CellBuffer diff) | emit ANSI for *its* terminal | VNC / framebuffer relay |
| 3 | display list (paint ops) | composite the ops | Skia picture / PDF page |
| 4 | **Tui item tree** + mutations | layout + paint + input | DOM / RDP-widgets / Flutter |
| 5 | **only Device state** | run the *whole* UI locally | **state seam (§3–§8)** |

Each rung in turn:

- **Rung 1 — ANSI bytes.** The server runs everything and emits final, already
  terminal-specific escape sequences; the wire carries those bytes verbatim and
  the client is a plain terminal that just paints them. This is what `ssh` to a
  TUI already is. Simplest possible client (any VT100-ish terminal), but the
  server must commit to the client's terminal type and color depth up front, and
  *every* change — including a one-cell update — is whatever bytes the emitter
  chose. No design needed: it's the status quo.
- **Rung 2 — cells.** The server lays out and paints into a `CellBuffer`, then
  ships a *cell diff* (a terminal-agnostic grid of styled glyphs, not yet ANSI);
  the client's only job is to turn cells into ANSI for *its own* terminal —
  applying its own color-tier downgrade, its own glyph fallbacks. This is
  `SocketAnsiTty` in `plans/011-tui-terminal-abstraction.md`. One terminal-type
  decision moves to the client, but layout/paint stay on the server, so every
  change still round-trips and resize re-sends a frame. (≈ VNC for text.)
- **Rung 3 — display list.** The server ships per-frame *paint operations*
  ("draw text T at (x,y) with style S," "draw border") rather than the resolved
  cell grid; the client composites them. It sits between cells and the tree:
  more abstract than a grid (resolution/positioning intent is preserved) but
  still post-layout and stateless frame-to-frame. We note it for completeness —
  it buys little over cells for a character grid (cells *are* nearly a display
  list at terminal resolution), so there is **no compelling use case yet** and
  no design.
- **Rung 4 — Tui item tree.** The server runs the document and ships the
  *retained widget tree* + mutations; the client holds real Tui widgets, lays
  them out against its own size, paints, and handles input. The scene seam —
  designed in full in §9. Heaviest renderer, but interaction and layout become
  local (cheap, snappy).
- **Rung 5 — Device state only.** Nothing about the UI crosses; the client owns
  the QML document and runs the entire UI, and only *data objects* (`SystemInfo`,
  `Gpio`) are remote proxies. The state seam — detailed in §3–§8. Fattest client
  (needs the document *and* the Tui module), least UI traffic.

**Rung 2 vs rung 4 — wire efficiency.** Since both can render the same UI
remotely, the choice between them is bandwidth, and it flips on workload.
**Rung-2 wire cost scales with the *visual* change; rung-4 with the *semantic*
change — and interaction or layout that doesn't change state is free in rung 4:**

| Event | Rung 2 (cells) | Rung 4 (tree) |
|-------|----------------|---------------|
| data change (clock tick, one label) | small cell diff | one `PropertyUpdate` — comparable |
| **scroll a long list one line** | near-full-screen cell diff *every step* | **zero** — local re-layout |
| **resize terminal** | full frame | **zero** — local re-layout |
| focus move / hover / caret | cell diff | **zero** — local |
| type a char | keystroke up + cell diff down, +RTT to *see* it | local echo (instant) + one debounced notify |
| initial paint | one full frame | `NodeInsert` per node — denser, can be heavier |

So rung 4 wins decisively on scroll/resize/navigation-heavy UIs and under
latency (§9.4); rung 2 is competitive only for the initial paint of dense static
screens — or as a **per-region fallback** for something rung 4 can't render
(§9.7). The decision is per-subtree, not global: run rung 4 and drop to rung-2
**cell-relay islands** where cheaper or necessary.

### 2.3 Rung 4 — the scene-tree cut (the dual of rung 5)

The interesting middle rung is **rung 4: ship the Tui item tree itself.** It is
the scene seam from §2.1 — the *server* owns the document, the *client* is a
headless renderer. The server streams *tree mutations*: "add a `Label` child at
index 2," "`Label.text = 'CPU 47°'`," with input and signals flowing back; the
client lays the tree out against its *own* terminal size, paints it, and handles
local input.

The key de-mystifier: **rung 4 is not a higher terminal abstraction.** A client
that "receives a Tui tree and renders it" runs the *exact* stack from
`plans/011-tui-terminal-abstraction.md`: `TuiAnsiTty → TuiTerminal → Screen`. The
only thing that differs is what *drives* its `Screen` — instead of a local QML
document instantiating and mutating the item tree, a **remote sync** does. So
rung 4 adds no new rendering layer; the new artifact is a **scene/tree channel**.
The full design is §9.

### 2.4 The asymptote — and why you stop short of it

Push rung 4 one notch further: make the transmitted tree
**renderer-agnostic** — a `Vbox` with `Label`s and a `Button` as *abstract*
widgets, not terminal-specific ones. Then the far side could be a terminal Tui,
*or* a Qt Widgets GUI, *or* HTML/DOM. "Terminal" becomes just one backend and
you've left the terminal world entirely, holding a portable UI description with
pluggable renderers.

But notice where that lands: **QML already *is* that description.** A
renderer-agnostic widget tree with properties, bindings and signals is what a
`.qml` document compiles to. So the "highest abstraction" is not something to
invent above `TuiTerminal` — it is the QML scene itself, and the only real
question is *where you cut the QML pipeline to put it on a wire*. §4 shows that
cut is constrained by `component.setData()` being a hard phase boundary. Every
rung above is just a different place to make the same cut.

### 2.5 Which policies do we build?

Same engine (§2.1), different home maps. The state seam (rung 5, §3–§8) is the
primary target. Rung 2 (cells) lives in the terminal-abstraction plan. Rung 4
(the scene seam) is designed in §9. Rung 3 is noted for completeness but has no
compelling use case yet. Mixtures (a server-side dashboard mirroring a client's
tree, two clients sharing one device, nested devices) are *also* just home
maps — no new mechanism needed.

## 3. Core model — "the import is the seam" (rung 5)

```qml
import Tui
import Device          // ← the seam

Screen {
    SystemInfo { id: sys }
    GpioController { id: gpio }

    Vbox {
        Label { text: "CPU: " + sys.cpuTemperature + "°C" }
        Label { text: sys.systemDescription }
        Button {
            text: "Toggle LED"
            onClicked: gpio.toggleLed()
        }
    }
}
```

- `import Tui` — always local. The client has the Tui module. Screen renders
  to the local terminal. Keystrokes are local. Layout is local.
- `import Device` — the seam. Resolves differently depending on mode:
  - **Local mode**: real C++ or QML types. Direct property access, direct
    method calls.
  - **`--serve` mode**: device exposes these types' QMetaObjects as interface
    descriptions, streams property changes and signal emissions, accepts
    method calls and property writes.
  - **`--remote-ui` mode**: client fetches interface descriptions from device,
    builds proxy QObjects with matching properties/signals/methods, registers
    them as the `Device` QML module, then loads the QML normally.

The QML document is identical in all three modes. Local vs remote is a
deployment choice, not a code change.

## 4. What the engine requires (hard constraints)

From our investigation of the QML engine pipeline:

1. **Type names must resolve at `component.setData()` time.** The engine
   compiles QML in that call. Unknown type → compile error.
2. **Property names must be known at compile time** for bindings to compile.
3. **Signal names must be known at compile time** for `onXyz` handlers.
4. **No custom QML syntax.** The parser is fixed.
5. **No custom pragmas.** The pragma list is a hardcoded if/else chain in
   `qqmlirbuilder.cpp`. Eight pragmas total. No registration API.
   `pragma Remote` is not possible without patching Qt.
6. **`component.setData()` is a hard phase boundary.** Before it: register
   types, modify source, set up imports. After it: type system is frozen.

Implication: the `--remote-ui` client must fetch interface descriptions and
register proxy types **before** loading the QML document. Two-phase load:

```
connect → fetch interfaces → build proxies → register module → setData() → create()
```

## 5. The Device module

The device-side types that get exposed remotely. Could be authored in C++
or QML.

### 5.1 C++ types (always works)

Normal QObjects with `Q_PROPERTY`, `Q_INVOKABLE`, signals. Registered as a
QML module via `qmlRegisterType` or `QML_ELEMENT`. The QMetaObject is fully
introspectable — properties, signals, methods, enums, all of it.

### 5.2 QML types (preferred for developer ergonomics)

```qml
// device/SystemInfo.qml
import QtQml
import Qore

QtObject {
    id: root
    property string systemDescription: "Raspberry Pi CM4"
    property real cpuTemperature: 0

    signal temperatureAlarm(real temp)

    function toggleLed() { /* ... */ }

    Timer {
        interval: 1000; running: true; repeat: true
        onTriggered: {
            var f = new QFile("/sys/class/thermal/thermal_zone0/temp")
            if (f.open(OpenMode.ReadOnly)) {
                root.cpuTemperature = parseInt(f.readAll()) / 1000
                f.close()
            }
        }
    }
}
```

When the QML engine loads this, it creates a real QObject. `cpuTemperature`
is a real `Q_PROPERTY`. `temperatureAlarm` is a real signal. The QMetaObject
can be introspected and serialized the same as a C++ type.

**RESOLVED (§10.1, probed Qt 6.8.x):** QML `function` declarations DO appear
as methods in the runtime-generated QMetaObject. Probe (a runtime-loaded
`QtObject` with two functions, a signal, two properties, introspected via the
repl meta-object walk): `toggleLed`/`addNums` are listed as callable methods
with signatures `QVariant toggleLed()` / `QVariant addNums(QVariant,QVariant)`;
the declared signal, the properties, and their auto-generated NOTIFY signals
(`cpuTemperatureChanged`) are all present. So remote method calls on
QML-defined types need no workaround. One consequence: QML `function`
parameters/returns are metaobject-typed as `QVariant` — `InterfaceDesc` method
arg types are opaque for QML-authored types (property types stay concrete), so
wire values must be self-describing. qmltc path unverified — irrelevant, qorejs
loads QML at runtime.

### 5.3 Module layout

Follows the existing pattern (cf. `TuiQml` module): a directory of `.qml`
files registered via `qt_add_qml_module` or as file-backed QML types. The
`--serve` endpoint loads them into a headless engine and exposes them.

**DECIDED (§10.2): fixed `Device` name in v1.** One name, zero discovery;
`--remote-ui` fetches "the" module. Named modules (`import MyRobot`,
`import Sensors`) wait until a real project needs two devices in one
document — nothing in the wire protocol forecloses them (`InterfaceDesc`
could grow a `module` field).

## 6. Architecture — the two sides

### 6.1 Device side (`--serve`)

```
QQmlEngine (headless — no TuiScreen, no terminal)
    │
    ├─ Load Device module types (C++ or QML)
    ├─ Instantiate each exported type
    ├─ Introspect QMetaObject → serialize interface description
    │
    └─ State server
         ├─ Stream property changes (Q_PROPERTY notify signals)
         ├─ Relay signal emissions
         ├─ Stream Log records (Log NetworkBackend → session channel)
         ├─ Accept method calls → invoke on real object → return result
         ├─ Accept property writes → setProperty on real object
         └─ Serve interface descriptions on request
```

The `--serve` mode does **not** load `app.qml`. It doesn't render. It's a
headless QoreJS process that owns the device state and talks the wire
protocol.

**DECIDED (§10.3): v1 does not serve QML source** — the client needs
`app.qml` on disk. Source-serving is a natural later add (the `--serve`
process already runs an http server; a static route is one `serveStatic`
call), enabling `qorejs --remote-ui device:4242` with no local file.

> **LANDED (2026-07-28), over the SOCKET rather than `serveStatic`.**
> `--remote-state host:port` with NO document asks `{t:"srcget"}` and runs what
> comes back (`{t:"src",entry,files}`), written into the same `QTemporaryDir` as
> the generated `Device` module so relative imports resolve. The device answers
> only when started with `QOREJS_SERVE_SOURCE` (a file or a directory;
> `QOREJS_SERVE_SOURCE_ENTRY`, default `app.qml`), and warns when that is set
> with no token. `serveStatic` was the obvious mechanism and the wrong one: an
> HTTP route would need its own copy of the auth check and its own TLS trust
> path, while this socket is already open, authenticated and encrypted. It stays
> the documented door for a browser/wui client. Test:
> `tests/tui/test-rung5-source.sh`.

**DECIDED (§10.4): v1 headless only.** `--serve` never renders. The
simultaneous case falls out of the homed-objects model later, for free: a
local TUI on the device is just **client zero** — an in-process document over
the *real* objects (no proxies, no wire), while remote clients hold proxies.
That requires the multi-consumer NOTIFY fan-out deferred with §10.5, so both
land together; nothing in v1 forecloses it.

**DECIDED (§10.5), REVISED 2026-07-27: multi-client, shared-broadcast.** v1
shipped single-client (a second connect refused with an `Error` frame) because
concurrent peers wedged the device; that turned out to be the GC defect in
§10.5a, not a concurrency problem, and the refusal is now lifted. The shape is
the **shared state + broadcast** half of wui's session design — ONE object
graph, one set of NOTIFY connections hoisted to process lifetime, fanned out to
N peers with provenance suppression per peer. (The other half, isolated
per-connection instances, is what `Session` gives the SCREEN seam; it does not
fit device state, where the whole point is that peers observe the same device.)
This also unlocks §10.4's local client zero.
>
> **Auth + TLS LANDED (2026-07-28), both seams.** TLS is `listenTls` driven by
> `QOREJS_TLS_CERT`/`_KEY` on the host and `QOREJS_TLS_CA`/`_INSECURE` on the
> client (new C++: `WebSocket.open(url, {headers, caFile, insecure})` — a
> credential belongs in a handshake header, never a URL). Auth is one new hook,
> `HttpServer.setWebSocketAuth(fn)`, evaluated inside the EXISTING upgrade
> verifier: refusing there means no socket wrapper, no engine, no `Session` is
> ever created for an unauthenticated peer. The shipped policy is a bearer token
> (`QOREJS_REMOTE_TOKEN`) plus an `Origin` allow-list for browser peers
> (`QOREJS_ALLOW_ORIGIN`); an embedder writes its own. Still out: per-peer
> authorization finer than "holds the token" — every admitted peer sees the same
> device. Tests: `tests/test-httpserver-wsauth.js`,
> `tests/tui/test-remote-auth.sh`, `tests/tui/test-remote-tls.sh`.

### 6.2 Client side (`--remote-ui`)

```
Phase 1: connect and discover
    ├─ WebSocket connect to device (§7)
    ├─ Fetch interface descriptions
    └─ Synthesize proxy QML source per type (§6.3 — codegen, no dynamic
       QMetaObject)

Phase 2: register module
    ├─ Write generated .qml + qmldir under a private import dir and
    │  addImportPath (or qmlRegisterType(QUrl,…) each) → "Device" QML module
    └─ qmlRegisterSingletonInstance the relay/channel object into the module

Phase 3: load QML
    ├─ component.setData(qmlSource)
    │     SystemInfo resolves → proxy type ✓
    │     sysInfo.cpuTemperature resolves → proxy property ✓
    ├─ component.create()
    └─ app runs — TUI renders locally, proxy properties sync over wire
```

### 6.3 Proxy QObject behavior

A proxy is a QObject whose QMetaObject mirrors the device type. At runtime:

- **Property read**: returns cached value (last update from device).
- **Property write**: sends `PropertyUpdate` to device; device applies it.
- **Signal emission**: device sends `SignalEmission`; proxy fires the signal
  locally so QML `onXyz` handlers fire.
- **Method call**: sends `MethodCall` to device; device invokes on real
  object; returns `MethodReturn` → the proxy method returns a **Promise**
  (§10.12 decided: always a promise, resolved by the correlated
  `MethodReturn`, rejected when `error` is non-empty; V4 has no
  `async`/`await` — quirk #2 — so callers use `.then()` chains).

**Proxy construction — synthesized QML, NOT a dynamic QMetaObject (decided,
probed Qt 6.8.x).** The only stock way to build a `QMetaObject` at runtime is
`QMetaObjectBuilder` — a *private* Qt API (`qmetaobjectbuilder_p.h`), which
qorejs does not touch. Instead the client **codegens a `.qml` file per
`InterfaceDesc`**: property/signal/`function` declarations, method bodies
forwarding to a relay singleton, `Component.onCompleted` self-registering the
instance. That loops through the engine's front door — and works because
QML-declared members land in the runtime metaobject (§5.2 probe). Second probe
(scratchpad `proxy-probe.js`, all green): a synthesized proxy self-registers
via the relay, external property writes (the `PropertyUpdate` apply path) drive
document bindings, externally-fired declared signals (the `SignalEmission`
path) reach `onXyz` handlers, and document-side method calls forward through
the relay with return values. The relay/channel object enters the module via
`qmlRegisterSingletonInstance` (public API); it also carries the connection
surface: `connected` property + `disconnected()` signal (exposed as e.g.
`Device.Remote`).

**Echo suppression — rung 5 inherits §10.18.** A client property write loops:
proxy set → `PropertyUpdate` up → device applies → NOTIFY → streamed back →
proxy `setProperty` → client NOTIFY → binding churn. Same shape as the scene
seam's controlled-input problem; the wui §9.1a answer (provenance-suppressed
relay: a client-originated apply is not echoed back to that client) applies
verbatim and lives in the same sync core.

**DECIDED (§10.6):** initial state is a **full property dump on connect**
(per-type snapshot rides `Hello`/`InterfaceDesc` exchange). Device state
objects are small (tens of properties); lazy subscription is machinery with no
measured win. Revisit only if a real device proves fat.

**DECIDED (§10.7): the metaobject IS the ACL.** Rung 5's trust model differs
from the scene seam's: here the *client owns the document* and is the
authenticated operator (it runs arbitrary JS regardless), so per-frame
filtering buys nothing — the trust boundary is the **device's declared API
surface**, gated at connection level by §10.13 auth. Concretely:

- A property is remotely writable iff it is writable in the QMetaObject —
  `readonly property` / no-`WRITE` refuses with an `Error` frame. The device
  author marks read-only state `readonly`, same as for any local consumer.
- Writes apply through the real setter, so device-side
  validation/clamping/rejection lives in the device type itself (where it
  must live anyway — the device can't trust any client).
- Any metaobject-exposed method is callable; don't declare what remote
  callers shouldn't touch — the exposed type IS the contract.
- wui §9.9b's seven-rule inbound whitelist stays **scene-seam-only**: there
  the client is an *untrusted renderer* mutating a server-owned document;
  input-owned-property filtering is meaningful. Here it has no analog.

**DECIDED (§10.8):** on disconnect, proxy properties **freeze at last value**;
`Device.Remote.connected` flips false and `disconnected()` fires so a document
can opt into UI (banner, retry). Breaking bindings or erroring reads would
crash documents that never opted into connection-awareness.

### 6.4 Logging over the session

In `--serve` / `--remote-ui` mode, the device's `Log` records stream to the
client over a session channel; the client surfaces them (console, a `LogView`,
etc.).

This is a **remote-ui deliverable, not a logging-framework one.** qorejs's `Log`
defines the backend *interface* (a session/network backend; see
`plans/done/010-qml-logging.md` §7); remote-ui provides the *transport* and selects the
backend by mode. Note the split: a **standalone** `NetworkBackend` (UDP/TCP/
syslog to an arbitrary collector) ships independently in `qml-logging` — the
remote-ui case is the special one where the sink *is* the session channel.

**DECIDED (with §10.10):** log records ride the same single WebSocket
connection as a distinct payload type on their own logical `channel` number —
no separate socket. The client-side sink is just another `LogBackend`
(qml-logging §7) fed by the session decoder.

> **LANDED (2026-07-26, state seam).** Records ride the state WebSocket as
> `{t:"log",rec:{level,category,file,line,time,msg}}`; the client narrows the
> subscription with `{t:"logfilter",default,filters}` (the control shape
> `Qore.LogNet`'s listen mode already defined). Three pieces, and the shape of
> each is the finding:
>
> - **Device side is a `LogBackend` in JavaScript.** `Log.callbackBackend(fn)`
>   (new, `lib/log/log-callback-backend.*`) is a deferred backend whose sink is a
>   JS function, so a transport the `Log` plugin knows nothing about needs no new
>   C++ — the host script frames and sends. `QJSValue` has no public `engine()`,
>   so the factory (`LogSingleton`, which has `qjsEngine(this)`) passes the
>   engine in.
> - **Client side is `Log.inject(rec)`** (new, `LogCore::inject`) — the exact
>   inverse: a record that did NOT come from this process's emission plane enters
>   the dispatch plane where `handler()` does (ring, stderr chain, sync fan-out,
>   deferred flush), so it is indistinguishable downstream — `history()`, a
>   `LogView`, every backend. It deliberately does NOT re-emit through
>   `QLoggingCategory`: the record already passed the DEVICE's source gate, and
>   re-emitting would need a local category named after the remote's and let the
>   local gate silently drop what the device chose to send. Categories are
>   prefixed (`dev.`), so `dev.*` addresses the whole remote half in one filter
>   key.
> - **The relay stays transport-only.** A Qt signal has many slots, so the client
>   host connects its own `ws.message` handler beside the adopted relay and picks
>   `log` frames out of the same stream — `lib/device-remote.qml` (copied verbatim
>   into every generated module) never learns about logging.
>
> Two defects the tests found, both about the SERVER's own voice. (a) The device
> host's `▶`/`◀` frame echoes are themselves log records, so shipping them makes
> every frame log a frame — an unbounded feedback loop, one turn per hop. It is
> muted per-category on the backend (plus an `m_inCallback` guard one level down
> in `CallbackBackend`, for the failing-`send`-warns case). (b) That category is
> NOT `"default"` as assumed: a qrc-embedded JS host's records are filed under the
> host file's stem by inference (quirk #35), so the mute is DISCOVERED at startup
> (log one record, read the ring's tail) rather than hardcoded to a name a rename
> would break. Filters being additive, the per-connection subscription is reset
> between clients with a new `LogBackend::clearFilters()`.
>
> Knobs: `QOREJS_REMOTE_LOG` (level or `off` — filtering happens at the device,
> so a muted channel costs no bandwidth) and `QOREJS_REMOTE_LOG_PREFIX`.
> Tests: `tests/test-log-callback.js` (the seam, no network),
> `tests/tui/test-rung5-log.sh` (e2e, both halves + the narration-leak
> assertion). Docs: `docs/qorejs/14-logging.md`, `docs/tui/15-device-state.md`.
> **LANDED for the SCREEN seam too (2026-07-28).** It needed a transport, not a
> design: `--serve`/`--remote-ui` gained a WebSocket transport (now the DEFAULT;
> `tcp://` opts back into the raw byte stream), where a BINARY message carries
> the tty stream and a TEXT message carries exactly the state seam's control
> vocabulary. The seam's own framing (§7.1, 0x01/0x02/0x03) travels unchanged
> inside the binary messages, so `lib/tui` did not change at all: the new piece
> is `WebSocketDevice` (`lib/qt-bindings/httpserver/web-socket-device.*`), a
> `QIODevice` view of a socket's binary channel, handed to a `Session` as
> `ttyDevice` while the HOST keeps the socket — which is why the control channel
> needed no Session plumbing and no new `Screen` forwarders.
>
> Two findings. (a) **`LogCore` is process-global** (`lib/log/log-core.h`), so on
> this seam — one engine per client, one process — a record originally carried no
> session identity: a subscriber saw every session's records. The channel is
> opt-in (`QOREJS_SERVE_LOG`) rather than on like the state seam's for that
> reason; per-session attribution has SINCE landed (`LogRecord::origin` +
> `Log.trackOrigins` + `LogBackend::setOriginFilter`, see the open-items list),
> so the channel is no longer single-tenant, but it stays opt-in — a session's
> records still pass through the host's own ring and stderr chain. (b) **`discoverOwnCategory` cannot be shared verbatim**: the category
> is inferred from the EMITTING frame's file (quirk #35), so the probe must be a
> closure defined in the calling host — extracting it into `remote-shared.js`
> silently muted the wrong category and put the host's narration back on the
> wire (caught by `test-rung5-log.sh`).
>
> Tests: `tests/tui/test-serve-log.sh`. Docs: `docs/tui/14-remote.md`.

## 7. Wire protocol

**DECIDED (§10.9, §10.10, §10.13): JSON frames over ONE `Qore.HttpServer`
WebSocket connection.** The transport answer was already in the repo:

- **Framing free** — one ws text message = one frame (ws does length
  delimiting; no hand-rolled TCP framing).
- **TLS free** — `listenTls` (already landed) gives wss.
- **Auth free** — the `addWebSocketUpgradeVerifier` cookie/Origin check is
  wui's *decided* §9.9 auth answer; this is the same door. v1: token optional
  (embedded LAN), TLS + token available day one for anything routable.
- **Same transport as wui's scene sync** — one sync core, two vocabularies;
  the `--serve` process is a `Qore.HttpServer` with a `ws(path, handler)`
  endpoint. Rung-2 (`SocketAnsiTty`) can later ride another path on the same
  server.
- **JSON, not protobuf, for v1** — in-tree precedent (worker `postMessage` is
  JSON-serialized, quirk #26), debuggable on the wire, no schema toolchain.
  QML-authored device methods are `QVariant`-typed anyway (§5.2 probe), so
  values must be self-describing — which JSON is. Protobuf/nanopb is deferred
  to the MCU case (§11), which may share the frame *shape* below but not the
  encoding.
- **Muxing (§10.10)**: single connection, logical `channel` field per frame.
  Channel 0 = control + object sync; log records (§6.4) get their own channel
  number as a `log` payload.

The message shapes below are therefore the **contract, not the encoding** —
read them as field layouts; v1 concretely sends
`{"channel":0,"prop":{"object_id":3,"property":"cpuTemperature","value":55.5}}`.

```protobuf
message Frame {
    uint32 channel = 1;           // 0 = control, 1+ = object streams (TBD)
    oneof payload {
        PropertyUpdate  prop = 2;
        SignalEmission  sig  = 3;
        MethodCall      call = 4;
        MethodReturn    ret  = 5;
        InterfaceDesc   iface = 6;   // QMetaObject serialization
        Hello           hello = 7;   // connection handshake
        Error           error = 8;
        // scene seam (rung 4, §9) extends with:
        NodeInsert      ins  = 9;
        NodeRemove      rem  = 10;
        NodeReparent    mov  = 11;
    }
}

message PropertyUpdate {
    uint32 object_id = 1;
    string property  = 2;
    Value  value     = 3;
}

// Value is deliberately wider than scalar-only: real device types carry
// `property var` / lists / maps, and OBJECT-VALUED properties must join the
// same id graph rung 4 uses for theme/skin (§9.6).
message Value {
    oneof kind {
        string s          = 1;
        int64  i          = 2;
        double d          = 3;
        bool   b          = 4;
        bytes  raw        = 5;
        bool   null_v     = 6;   // null/undefined
        ValueList list    = 7;   // recursive
        ValueMap  map     = 8;   // recursive, string keys
        uint32 object_ref = 9;   // id of another synced object (§9.6 id graph)
    }
}
// Dates: ISO-8601 string in v1 (matches the worker JSON precedent, quirk #26).
// In JSON encoding, list/map are native arrays/objects; object_ref and raw
// need a tagged wrapper ({"$ref":3}, {"$bytes":"<base64>"}).

message SignalEmission {
    uint32 object_id = 1;
    string signal    = 2;
    repeated Value args = 3;
}

message MethodCall {
    uint32 request_id = 1;
    uint32 object_id  = 2;
    string method     = 3;
    repeated Value args = 4;
}

message MethodReturn {
    uint32 request_id = 1;
    Value  result     = 2;
    string error      = 3;   // non-empty = exception
}

message InterfaceDesc {
    string       type_name = 1;
    repeated PropertyDesc  properties = 2;
    repeated SignalDesc    signals    = 3;
    repeated MethodDesc    methods    = 4;
    repeated EnumDesc      enums      = 5;
}

message PropertyDesc {
    string name     = 1;
    string type     = 2;    // "QString", "double", "bool", etc.
    bool   writable = 3;
    string notify   = 4;    // notify signal name, if any
    bool   constant = 5;    // no NOTIFY: snapshot at connect, never streams
}
```

**NOTIFY-less properties (decided):** a property with no NOTIFY signal cannot
stream — it is marked `constant`, sent once in the initial dump, and never
updated. The `--serve` introspector warns on non-CONSTANT NOTIFY-less
properties so the device author knows the client will see a stale value.

```protobuf
```

The **scene seam (§9)** reuses `PropertyUpdate`/`SignalEmission`/`Value`
verbatim — `object_id` is the node id — and adds the three tree-structure
frames (`NodeInsert`/`NodeRemove`/`NodeReparent`, §9.5).

## 8. What this is — and is not

The **state seam (rung 5)** specifically:

- **Is not a remote display protocol** (VNC/SPICE for TUI). The client runs a
  real QML engine with real TUI widgets; only the *data objects* are remote.
  (Rungs 2 and 4 in §2 *are* display-ish — they are different cuts. Rung 4 is
  designed in §9.)
- **Is not Qt Remote Objects.** Similar model (source/replica), but QtRO is a
  heavy separate module. This is a lightweight protocol purpose-built for
  QoreJS, leveraging the fact that both sides speak QML natively.
- **Does not require code changes to existing QML.** Local mode is identical to
  today. The `Device` import is the only addition.
- **Is not the MCU case.** That's a different host (nanopb, no QML engine on
  device). The protocol might converge, but the design is separate (§11).

## 9. Scene seam (rung 4) — design

The dual of the state seam: the **server runs the document**, the **client is a
headless renderer**. The client's stack is the ordinary
`TuiAnsiTty → TuiTerminal → Screen` (`plans/011-tui-terminal-abstraction.md`); its
`Screen` is driven by a remote tree-sync instead of a local document.

### 9.1 The client has the Tui vocabulary

Rung 4 does **not** ship generic nodes carrying "paint these cells." It ships
instances of the shared **Tui widget vocabulary** (`Label`, `Vbox`, `Button`,
`List`, …), and the client has the `Tui` module (`import Tui` is local in every
mode). A `Label` on the wire becomes a *real* `Label` on the client that
measures, lays out and paints itself. The wire carries only **authored inputs**,
never geometry or pixels.

### 9.2 Property buckets

`TuiItem`'s properties split into three buckets with different sync rules — the
buckets, not a generic diff, are the design:

| Bucket | Examples (real `TuiItem` props) | Crosses? | Authority |
|--------|----------------------------------|----------|-----------|
| **Authored inputs** | `text`, `visible`, `border*`, `theme`, `skin`, `flexDirection`, `spacing`, `justifyContent`, `alignItems` | **server → client** | server (the document) |
| **Layout outputs** | `x`, `y`, `width`, `height` (and `contentW/H` for standard widgets) | **never** | client computes — runs Yoga + measures locally |
| **Interaction state** | `focus`/`activeFocus`, `Input.text` while typing, scroll offset, `TextEdit` caret | client → server **notify** | client (optimistic) |

The point of rung 4 over rung 2 (cells) is **local re-layout on resize with no
round-trip** — which works *because* `x/y/w/h` are never shipped. The server
ships layout *inputs* + tree *structure*; the client's Yoga produces geometry
against its own terminal size.

### 9.3 Binding results, not expressions (decided)

`text: "CPU: " + sys.cpuTemperature + "°C"` references `sys`, which lives on the
server (the document runs server-side). The client has no `sys`, no document JS,
no binding context. So the server **evaluates every binding and ships the
result**: when `sys.cpuTemperature`'s NOTIFY fires, the server re-evaluates the
binding and pushes `PropertyUpdate{node, "text", "CPU: 47°C"}`.

Consequences:
- **Client `TuiItem`s have no bindings.** They are inert objects set imperatively
  by incoming updates. *All* reactivity lives on the server. (Shipping
  *expressions* would require the client to hold the referenced objects and run
  the document's JS — i.e. it would *be* rung 5. So "results vs expressions"
  collapses: expressions are not rung 4.)
- **Handlers run server-side.** `onClicked: gpio.toggleLed()` is document JS, so
  a client click cannot run it locally — the client emits a semantic signal and
  the server runs the handler (§9.4).

This is the rung-5 proxy mechanism mirrored: rung 5 ships Device values to where
the binding runs; rung 4 ships the binding's *output* to where it is displayed.

### 9.4 Input / focus authority (decided)

Framing: remote-logic latency is **not a rung-4 defect** — it is inherent to any
remote logic, *worst* at rung 2 (where even the echo of your own typing
round-trips, the problem mosh solves) and *absent* at rung 5. Rung 4 is the
**mitigation**: because the widget is real on the client, it can echo locally and
notify the server async. The mechanism is just to put authority where the speed
is. Authority splits on latency tolerance:

- **Discrete semantic actions** (`Button.clicked`, `List` activate, `Checkbox`
  toggle) trigger document logic → **round-trip**. The client hit-tests locally,
  maps the input to the focused widget, emits `SignalEmission{node, "clicked"}`;
  the server runs the handler. A round-trip on a discrete action is fine.
- **Continuous interaction state** (typing into `Input`, scrolling, caret
  movement, `List` highlight, focus traversal) is **client-authoritative with
  optimistic local echo**: the client's real widget handles the keystroke,
  updates its own property, repaints immediately, then notifies the server
  (debounced) so server-side bindings update.

Focus traversal (Tab, arrow-nav) is client-local (snappy — the client runs the
same `Screen` focus logic), but `activeFocus` can drive server bindings, so
focus changes notify back. The rule: **a property is client-authoritative iff
local input mutates it faster than RTT tolerates** (text, scroll, caret, focus);
everything else is server-authoritative. The contention case (server binding
writes `input.text` while the user types) needs echo-suppression / server-wins
reconciliation — the "controlled input" problem. Each widget declares its small
set of input-owned properties.

### 9.5 Identity + change relay — no diff algorithm (decided)

Every server-side `TuiItem` gets a **stable uint id**, the *same id space* as
rung-5's `object_id`. Structure syncs with three new frames; steady state reuses
rung-5's frames with `object_id` = node id:

```protobuf
NodeInsert   { uint32 id; string type; uint32 parent_id; uint32 index;
               repeated PropertyUpdate initial; }   // type = nearest client-known Tui type
NodeRemove   { uint32 id; }
NodeReparent { uint32 id; uint32 new_parent_id; uint32 index; }
// NodeReparent with new_parent_id == current parent = in-parent reorder
// (applied sequentially; DOM client: insertBefore(node, children[index])).
// Load-bearing for keyed Repeater reconciliation — 020-wui.md §6.5.7.
// then: PropertyUpdate{id,...} and SignalEmission{id,...} (client→server)
```

The elegant part: **the server does not diff.** It runs the real document, so it
connects to each `TuiItem`'s property **NOTIFY** signals and forwards changes as
they fire, and hooks `childEvent`/`QChildEvent` (which `TuiItem` already handles
for its visual tree) to detect inserts/removes. **The QML engine's own change
notifications *are* the diff.** Granularity follows naturally: per-property for
steady state, per-subtree for structure. Coalesce all updates from one server
event-loop turn into a single flush (same batching instinct as `scheduleRender`).
Reconnect = full re-dump (a tree-hash delta-resync is a later optimization).

### 9.6 Unification + custom-component flattening

> **Rung 4 = rung-5 object-sync + a visual-tree-structure overlay
> (parent/index/insert/remove) + reversed authority (server owns the objects,
> client mirrors).**

`theme`/`skin` are object-valued properties → just *more synced objects* in the
same id graph (a `Theme` is a `NodeInsert` of a non-visual node; properties
reference it by id). Because they are synced as objects, **client-local
theming/skinning still works** — the client holds a real `Theme` and resolves
colors against *its* terminal's color tier.

The payoff: **custom components flatten to the nearest client-known base type.**
The server already instantiated the document, so `MyButton.qml { Item { Label{}
} }` exists server-side as a real object tree; the server ships each node typed
as the nearest type the client's `Tui` module knows (`MyButton → Item`, children
as themselves). So **the client needs only the base `Tui` vocabulary — never the
app's `.qml` files** — whereas rung 5 needs the whole document on the client.
That is rung 4's distinguishing advantage.

### 9.7 Measurement — rung-4-only, and usually empty

This effect is **specific to rung 4** (rung 5's client runs the whole document,
so it has every widget; rung 2 measures server-side only) and, in practice,
**empty under QML-only visual authoring**. A **wrapping** text widget's
`contentHeight` depends on the available width, which the client only knows after
*its* layout — fine *if* the client has that widget's real measure logic. It does
for every standard Tui type and every QML composition over them (the TuiQml
twins), since those flatten to types the client knows and self-measure. So if
visual widgets are authored in QML, the client always has what it needs and this
never fires.

The lone trigger is a **custom C++ leaf widget present server-side but absent
from the client's `Tui` module** — flattened to a base `Item` with no measure
func. Options, in order: (a) author it in QML instead (then it's not a leaf the
client lacks); (b) install the C++ widget on the client; (c) ship a
server-measured fixed `contentW/H` (no reflow); or — the general escape hatch —
(d) **degrade that subtree to a cell-relay island**: the server renders just that
node to cells (rung 2) and ships the rectangle, which the client blits into the
laid-out rect (`CellBuffer::blit()` already exists). (d) means there is no widget
the system *cannot* handle — only ones that degrade to a framebuffer patch inside
the otherwise-semantic tree. Tracked as §10.20.

## 10. Open questions

### The MVP slice (answers §10.16 — decided 2026-07-16)

> **POC LANDED (hand-written proxy first, zero-C++, `examples/device/`).** A
> stepping-stone slice-0 that hand-writes the proxy module instead of codegenning
> it, to de-risk the wire + sync + promise + module-registration mechanics before
> the introspection/codegen work. Key find: the whole thing needs **no C++ and no
> rebuild** — a `Device` module resolves via `$QML_IMPORT_PATH`, the relay is a
> pure `pragma Singleton` (`proxy/Device/Remote.qml`, owns the client WebSocket),
> and the transport is the existing `require('qore:httpserver')`. The device host
> exposes a real `device.qml`'s metaobject state (properties via `repl.schemaOf`,
> filtered to scalar live values), `app.qml` is transport-unaware. All four
> mechanics proven green — property streaming, method-call Promise (correlated
> `MethodReturn`, resolve from `ws.message` so microtasks drain, quirks #4/#33),
> signal → `onXyz`, two-way write with single-client provenance suppression
> (§10.18 / wui §9.1a mech 1). Single-client refusal works. Covered by
> `tests/tui/test-rung5-poc.sh`.
>
> **Step 1 LANDED — `InterfaceDesc` introspection.** `repl.interfaceOf(obj,
> includeInherited?)` (`lib/qore-runtime/repl.cpp`) serializes a whole QMetaObject
> to the §7 descriptor: `{typeName, properties, signals, methods, enums}`, arrays
> in declaration order so `JSON.stringify` is deterministic and hashable for
> §10.14's version guard. Three decisions worth keeping:
> (a) it is a **new API, not an extension of `schemaOf`** — `schemaOf` speaks the
> cli field-type vocabulary (`int`/`float`/`string`) and is consumed by
> `lib/cli.js`, whereas the wire needs raw metaobject type names
> (`QString`/`double`/`QVariant`); mapping to a QML keyword (`double` → `real`) is
> the client codegen's job.
> (b) **`signals` excludes property NOTIFY signals** — they are implied by
> `properties[].notify`, and a codegen emitting both would declare a signal next to
> the property that already generates it.
> (c) the walk is **declared-only by default** (`propertyOffset`/`methodOffset`/
> `enumeratorOffset`), so a QML document type reflects exactly its own
> declarations and no QObject noise (`objectName`/`deleteLater`/`destroyed`)
> reaches the wire; `includeInherited` gives the full walk a C++ wrapper needs.
> Probe result worth recording: a QML `signal temperatureAlarm(real temp)` keeps
> BOTH its parameter name and its concrete `double` type in the runtime
> metaobject — only QML `function` params/returns degrade to `QVariant` (§5.2).
> The device host adopted it: streamed-property set decided by declared type
> (`QVariant` alone falls back to a live-value scalar check, which is what drops
> the circular `Timer` prop), signal list and a **method allow-list** derived from
> the descriptor (§10.7's ACL now covers methods, not just property writes), a
> `{t:"iface"}` first frame, and a warning on a non-CONSTANT NOTIFY-less property.
> Tests: `tests/test-repl-interface.js`.
>
> **Step 2 LANDED — proxy codegen + version guard.** `lib/device-proxy.js` turns
> the `iface` frame into proxy QML (the hand-written `proxy/` module is deleted);
> `lib/device-remote.qml` is the relay, now hand-written *transport only* and
> copied verbatim into each generated module;
> the client host takes `<host:port> <app.qml>` (step 3 made it `--remote-state`).
> Decisions and findings worth keeping:
> (a) **The host script is forced, not stylistic.** `import Device` resolves when
> the app document is *compiled*, so codegen must precede the load. Consequently
> **no connection ⇒ no types ⇒ no UI**: an unreachable device now exits nonzero,
> where the POC could run a document with `Remote.connected === false`. §10.8
> freeze still governs everything *after* a successful connect.
> (b) **One connection, not two.** The host opens the socket to fetch the
> descriptor and hands that live socket to the relay (`Remote.adopt(ws, url,
> hash)`) before loading the app — a reconnect-after-codegen would trip the
> single-client refusal (§10.5). The relay therefore no longer reads `argv` or
> opens anything itself.
> (c) **The relay caches state and replays it on `register()`.** Proxies register
> in `Component.onCompleted`, i.e. *after* the connect-time dump has arrived; a
> property that never changes again (a `readonly model`) would otherwise sit at
> its zero value forever.
> (d) **The device sends the FILTERED descriptor**, not the raw walk: the client
> cannot reproduce the streamable test (deciding a `QVariant` property needs live
> values). The frame also gained `name` — `interfaceOf().typeName` on a QML
> document is `QObject_QML_<n>`, so the device names its exported type via
> `objectName` (file stem as fallback).
> (e) **Version guard (§10.14)**: `hash` is a SHA-256 of the sent descriptor; the
> relay compares it on every later `iface` frame (i.e. on reconnect) and, on
> mismatch, logs, rejects pending calls, fires `interfaceChanged()`, closes and
> freezes. Hot regeneration is impossible by construction — the proxy types are
> already compiled into the engine.
> (f) One new host global, **`addImportPath(dir)`** (`lib/qore-runtime/import-path.*`),
> the only C++ in the slice: the engine's import path list is fixed at startup, and
> a runtime-GENERATED module needs a door onto it. `--remote-state` reuses it.
> Tests: `tests/test-device-codegen.js` (generator + a real compile of the output),
> `tests/tui/test-rung5-guard.sh` (guard across a reconnect), with
> `test-rung5-poc.sh`/`test-rung5-lifecycle.sh` re-pointed at the codegen client.
>
> **Step 3 LANDED — first-class binary modes.** `qorejs --serve-state
> <device.qml> [host:port]` and `--remote-state <host:port> <app.qml>` now sit
> beside the screen seam's `--serve`/`--remote-ui`: `runServeState`/
> `runRemoteState` in `app/qorejs/remote-mode.cpp`, dispatched from `main.cpp`,
> with the two example scripts MOVED to `app/qorejs/{serve,remote}-state-host.js`
> and embedded as qrc. Decisions and findings worth keeping:
> (a) **The binary carries the generator too.** `lib/device-proxy.js` and
> `lib/device-remote.qml` are embedded BY PATH
> (`qt_add_resources(... BASE "${CMAKE_SOURCE_DIR}/lib" ...)`), not copied —
> `lib/device-proxy.js` is still `require`d from disk by
> `tests/test-device-codegen.js`, and a second copy of the one file whose two
> seams must agree would be a silent-drift hazard. This closes a latent
> deployment hole: nothing installs `lib/*.js`, so until now the state seam only
> worked from a source checkout.
> (b) **`require()` learned the resource scheme** — a `qrc:/` or `:/` request
> bypasses file resolution and loads through `QFile` (`require.cpp`). The bare
> `:/` form already resolved by accident (it misses the `./ ../ /` branch and
> `QDir::filePath` passes `:/` through); `qrc:/` did not, and one normalized
> cache key per module now guarantees a single instance.
> (c) **The relay copy is seam-agnostic and needed no change.** A qrc-loaded
> module's `__dirname` is `":/qorejs"` (`QFileInfo::absolutePath` on a resource
> path), which is exactly where `device-remote.qml` is embedded — so
> `writeModule`'s `Fs.copy(__dirname + "/device-remote.qml", …)` works from
> either door. The resource copy lands **0444** (QFile::copy takes resource
> permissions), which makes the pre-existing `Fs.remove`-before-copy
> load-bearing on a regeneration rather than a convenience.
> (d) **`tracker.disableAutoQuit()` replaced the client script's 1-hour
> `setInterval`** keep-alive. Same contract (a dropped link freezes the UI,
> §10.8, rather than ending the process), minus an hourly wakeup on an embedded
> target. `exit()` is `QCoreApplication::exit`, independent of the tracker, so
> the connect deadline and every early-failure path still fire.
> (e) **C++ validates arity only.** Bad port, listen failure, unreachable/
> refusing device all stay in the JS hosts with their existing wording, so the
> message reads the same however the host was launched.
> (f) **A JS host's failure paths must unwind themselves** — `exit()` is
> DEFERRED (quirk #7), so `print(msg); exit(1);` keeps executing. Left as-is,
> `--serve-state` with a rejected `host:port` went on to load the device, attempt
> the bind, and print the `serving … on host:0` readiness line a harness greps
> for the port (exit code still 1, by quirk #6's stickiness — the bug hid behind
> a correct exit status). Both hosts now wrap their body in `main()` and fail via
> `return fail(msg)`; `tests/tui/test-remote-args.sh` asserts the ABSENCE of the
> readiness line, not just a non-zero exit. Same reason the client detaches all
> three early handlers before reporting: a refused connect delivers `closed` AND
> `error`, and deferred exit lets both print. It reports by socket STATE (did
> `connected` ever fire?), not by which signal arrived first — Qt emits `closed`
> before `error`, so the arrival order blamed "closed before sending its
> interface" for a device that was never there.
> Tests: `tests/test-qrc-require.js` (the embedded-module seam), the three
> `test-rung5-*.sh` re-pointed at the flags — converting existing end-to-end
> coverage into coverage of the modes — and `tests/tui/test-remote-args.sh`
> extended to all four modes. Docs: `docs/tui/15-device-state.md`.
>
> **Coverage + examples round (after step 3).** Two real defects fell out of
> writing them, which is the argument for both:
> (a) **The `_` convention covered properties only — methods were published
> unfiltered.** `streamable()` dropped `_`-prefixed properties, but the method
> allow-list was `iface.methods` verbatim, so a device's private helpers were
> CALLABLE by any peer: `examples/device/proc-device.qml` (the first device with
> realistic internals) published `_readText(path)` and `_poll` — an
> arbitrary-file read over the wire. The filter is now shared by properties,
> methods and signals. Only a raw client can provoke this — the generated proxy
> drops `_` names, so no proxy-path test could ever have caught it, which is why
> `tests/tui/rung5-acl.js` (hand-built frames, no proxy module) exists at all.
> (b) **The connect-time dump lands AFTER the app document loads.** The relay's
> replay-on-`register` made this invisible to bindings, so it went unnoticed:
> proxies register during the load while the dump frame is still in flight, so an
> imperative read in `Component.onCompleted` sees the proxy's zero value. Nothing
> to fix (bindings are the normal case), but it is documented now
> (`docs/tui/15-device-state.md` "Bind, don't read at startup") and pinned by
> `fixtures/rung5-negative.qml`.
> Also landed: reconnect RESUME on an unchanged hash (`test-rung5-reconnect.sh` —
> the guard test alone could not distinguish "refuses a changed device" from
> "refuses every reconnect"); end-to-end name-collision handling
> (`test-rung5-hostile.sh`); the deployment claim tested for real
> (`test-rung5-standalone.sh` — binary + `qml/` copied out, run from `/`); and
> three examples that are each a composition test: `proc-device.qml`/`proc-app.qml`
> (a non-synthetic device), `cli-app.qml` + `cli-tree.js` (`lib/cli.js` over a
> proxy — `cli.qobject` reflects any object with `Q_PROPERTY`+NOTIFY, and a
> generated proxy is one; only the write path needed an adapter, since assigning a
> proxy property stays client-side), and `local/Device/` (the "same document runs
> locally" claim, tested by running the REMOTE fixtures against it unchanged).
> One framework gap closed on the way: `cli.verb` was wired for `resource` nodes
> only, though a singleton — a device node — is where an action most often
> belongs.
>
> **Log channel LANDED (§6.4)** — the last slice-1 item, so the rung-5 MVP slice
> is complete for the state seam. Deferred past it, unchanged: multi-client,
> source serving, named modules, lazy subscription, reconnect delta-resync. (The
> SCREEN seam's log channel landed 2026-07-28 — see §6.4; multi-client, source
> serving, TLS/auth landed the same day.)

**Rung 5 first.** It is the primary target (§2.5) and — unlike rungs 2/4 — it
needs **zero terminal-abstraction work**: the client renders with the ordinary
local stack; only data objects are proxies. Buildable now. Slice 1:

- `qorejs --serve app-dir/` — headless engine, loads the `Device` module,
  introspects, runs a `Qore.HttpServer` ws endpoint (§7).
- `qorejs --remote-ui host:port app.qml` — connect, fetch `InterfaceDesc`s,
  codegen proxy QML (§6.3), register `Device` + relay singleton, load the
  local `app.qml`.
- **Fixed `Device` module name** (§10.2 v1) — one name, zero discovery; named
  modules later if a real project needs two devices in one document.
- **Client has `app.qml` locally** (§10.3 v1) — `--serve` does not serve QML
  source. Source-serving is a nice-to-have on top of the same http server.
- **Multi-client, shared-broadcast** (§10.5; single-client in the first cut,
  lifted 2026-07-27 with the §10.5a fix) — one device object, NOTIFY
  connections hoisted to process lifetime, per-peer provenance suppression and
  per-peer log subscription. Peers are retired on a failed send, not only on
  `closed`.
- **Full dump on connect** (§10.6), **freeze + `Device.Remote.connected`** on
  disconnect (§10.8), **promise-returning methods** (§10.12).
- **Version guard** (§10.14 v1): `Hello` carries a hash of the serialized
  `InterfaceDesc` set; a reconnecting client with a stale hash gets a clean
  "interface changed, restart" error instead of undefined behavior.
- Log channel (§6.4) rides along early — it is one payload type and gives the
  slice immediate debugging value. ✅

Deferred past slice 1: named modules, lazy subscription, reconnect delta-resync,
rung 4 (waits for tui-remote + wui sync core convergence), rung 2, MCU (§11).
(Multi-client landed 2026-07-27; source serving, TLS/auth and the SCREEN seam's
log channel landed 2026-07-28.)

**Open, and each is real work rather than a knob:**

- ~~**Per-session log attribution (§6.4).**~~ **LANDED (2026-07-28).**
  `LogRecord` gained an `origin`, stamped by `LogCore` when a host opts in with
  `Log.trackOrigins(true)`; a per-peer backend narrows to it with
  `setOriginFilter` (deliberately outside `LogFilter` and NOT reset by
  `clearFilters`, so a peer's own `logfilter` cannot widen the host's
  containment). The interesting part is how the emission path learns the origin
  **without `qore-runtime` linking the dlopen'd, host-portable `Log` plugin**:
  it does not: the origin travels as a plain DYNAMIC PROPERTY. `JsSession::
  setOrigin` writes `logOrigin` on the session's `QQmlEngine`, and a qApp event
  filter inside `LogCore` reads it back off `qmlEngine(receiver)` before each
  delivery — which is what covers ASYNC records (a document's `Timer`, signal
  handler or promise callback has no host frame to scope it). Direct host→session
  calls (`load`/`evaluate`/`invoke`) run in the host's own frame with no event at
  all, so an RAII `OriginScope` in `session.cpp` parks the name on a qApp
  property for their duration and the two resolve narrowest-first. Cost is zero
  until tracking is on (one atomic read). **The input path needed a third scope,
  found by writing the example**: a served `Screen`'s `ttyDevice` is the HOST's
  socket, so the record a key handler logs was attributed to the host and
  silently dropped from the peer's stream — a served TUI's most interesting
  records. `load()` now BRACKETS the `readyRead` of any `QIODevice` passed as an
  initial property, connecting the set-scope slot before the document exists and
  the restore-scope slot after it (Qt calls slots in connection order, so the
  document's own reader runs between them). Remaining limit, still **lossy rather
  than leaky**: the event origin is sticky until the next delivery (but a
  delivery to a host-owned object CLEARS it, so stickiness cannot cross
  sessions), and a record emitted during an event delivered to some OTHER
  host-owned object is attributed to the host. Test: `tests/tui/test-serve-origin.sh` (two overlapping peers,
  one document that tags itself per engine; asserts each peer sees exactly its
  own tag, over BOTH attribution paths).
  The backend filter only covers sinks, and the same leak sat one layer up:
  **`LogView` binds `Log.history()` — the process ring — not a backend**, so a
  viewer placed INSIDE a served document (the natural way to get a log pane on
  this seam, since the `--remote-ui` client is a dumb ANSI renderer with no local
  widget tree) showed every tenant. It gained `originFilter`, defaulting to a new
  per-engine `Log.origin`: a QML singleton is per-engine, so the served document
  reads its own session's name without the host passing anything in, and the
  property is empty — inert — in a single-engine host or with tracking off. Test:
  `tests/tui/test-logview-origin.sh` (the widget) + `test-serve-logview.sh` (the
  composition end-to-end, two clients scraping their own rendered frames);
  example `examples/tui/remote-logview.qml`. Two defects fell out of writing
  that example, neither visible from the backend side: the keystroke gap above,
  and — reported from a real two-client run — that `serve-host.js` turned
  tracking on INSIDE the `QOREJS_SERVE_LOG` branch, so in the default
  configuration (wire channel off, which is exactly how an on-screen pane is
  used) `Log.origin` was empty, the filter inert, and every pane showed every
  client. Tracking is now unconditional on `--serve`: the wire channel and the
  on-screen pane are independent consumers of the same attribution.
- **Per-peer authorization.** The upgrade gate answers "may this peer connect",
  not "may this peer call `reboot()`". Every admitted peer of a `--serve-state`
  device gets the same metaobject surface — the `_`-prefix convention is a
  device-wide published/internal line, not a permission model.
  **Designed, not implemented: `plans/021-remote-authz.md` (2026-07-28).** Picked:
  identity from an in-band `{t:"hello",token}` frame (not a correlated upgrade
  verdict — `QHttpServer` gives no user-data channel between the verifier and
  `newWebSocketConnection`, and the app layer does not need one); policy split
  into deployment `principal → role` (`QOREJS_REMOTE_TOKENS`/`QOREJS_REMOTE_ACL`)
  and document `member → role` (an `_acl` property beside the members, so it
  versions with them) over four verbs `r`/`w`/`x`/`s` (signals separate from
  reads); enforced at all four points — `iface` projection, dump+fan-out,
  inbound re-check, log subscription — with read-denies hidden and write-denies
  explicit. Two shipped features move under it: the §10.14 hash becomes
  per-principal (over the PROJECTED descriptor) and §10.3 source serving becomes
  a capability. The SCREEN seam gets no member ACLs — principal arrives as a
  `Session.load` initial property and selects the document. **The SCREEN-seam
  half LANDED (2026-08-05, `plans/021-remote-authz.md` §6):** a `hello`/`welcome`
  handshake over the control TEXT channel, principal as an initial property, a
  `principal → app.qml` map (`QOREJS_SERVE_DOCS` / ACL `doc`), and the principal's
  log grant clamping the `QOREJS_SERVE_LOG` channel. Covered by
  `tests/tui/test-serve-authz{,-doc,-log}.sh`.

- **`tests/tui/test-rung5-multiclient.sh` flake — RESOLVED (2026-07-28), and it
  was the FIXTURE, not the seam.** The earlier note here called it "a real
  STATE-seam defect" and pointed at the connect-time `dump` race or the
  `MethodReturn` correlation. Both wrong; the diagnosis is kept because the
  wrong one is instructive. It failed ~1 run in 3 with:

  ```
  FAIL: client B exited 1
  PASS stream cpuTemperature=40
  device: ledOn -> true
  device: ledOn -> false
  FAIL toggleLed returned false
  ```

  A server log from a failing run settles it — exactly two `ledOn` transitions,
  one per peer, and the `MethodReturn` each peer got was the value its own call
  really produced:

  ```
  device: ledOn -> true      <- peer B's toggleLed()  -> returns true
  device: ledOn -> false     <- peer A's toggleLed()  -> returns false
  ```

  `ledOn` is ONE property on ONE device object shared by every peer, and
  `toggleLed()` mutates it. `rung5-check.qml` asserts `toggleLed() === true` and
  then reads `ledOn` back — assertions that assume exclusive ownership of device
  state. Under the shared-broadcast model of §10.5 that assumption is simply
  false; two peers toggling interleave and whichever lands second sees `false`.
  Nothing was lost or misrouted.

  **The general rule this leaves behind: a multi-client test may only assert
  peer-LOCAL invariants.** Shared read-only state (streamed properties) and
  broadcasts (signals) are fine; a mutation of shared device state is not, and
  neither is a read-back around it. The fix is
  `tests/tui/rung5-check-concurrent.qml` — stream + signal unchanged, and for
  the method mechanic `echo(token, "x")` with a per-peer random token: a pure
  function of its arguments, so exclusivity-free, and a *stronger* multi-client
  check than `toggleLed` was, since a reply correlated to the wrong call or
  fanned out to the wrong peer now fails it. `rung5-check.qml` keeps its
  toggle/write assertions for the single-client tests that own those mechanics
  (poc, acl, auth, tls, standalone, local). 15/15 green after; ~1 in 3 before.

### Index

Indexed for cross-reference from sections above. Rung-4 core decisions are
**resolved in §9** (binding results §9.3, input authority §9.4, identity/diff
§9.5); rung-5 core decisions in §6.3/§7 and the MVP slice above.

| # | Question | Affects | Notes |
|---|----------|---------|-------|
| 10.1 | QML `function` → QMetaObject reliability? | §5.2 | **RESOLVED (probed 6.8.x, see §5.2):** functions/signals/properties/NOTIFY all surface in the runtime metaobject; QML function params/returns are `QVariant`-typed, so wire values must be self-describing |
| 10.2 | Fixed `Device` module name or configurable? | §5.3 | **DECIDED v1: fixed `Device`** (MVP slice); named modules when a real project needs two devices |
| 10.3 | Does `--serve` serve QML source too? | §6.1 | **LANDED (state seam, 2026-07-28)**: `{t:"srcget"}` → `{t:"src",entry,files}` over the state socket (not `serveStatic` — the socket is already authenticated + encrypted), gated on `QOREJS_SERVE_SOURCE`. The SCREEN seam needs none: its client renders ANSI and never sees a document |
| 10.4 | Serve + local TUI simultaneously? | §6.1 | **DECIDED: v1 headless only**; later = local "client zero" document over the real objects, lands with 10.5's multi-client fan-out |
| 10.5 | Multiple clients per `--serve`? | §6.1 | **DECIDED: multi-client, shared-broadcast** (2026-07-27). Shipped single-client first; the blocker was the §10.5a GC defect, not concurrency. One device object, hoisted NOTIFY fan-out, per-peer provenance suppression + log filter, peers retired on a failed send |
| 10.6 | Initial state: full dump or lazy? | §6.3 | **DECIDED: full dump on connect** — device state objects are small; lazy is machinery with no measured win |
| 10.7 | Bidirectional property writes? | §6.3 | **DECIDED (rung 5): the metaobject IS the ACL** — writable iff QMetaObject-writable (`readonly` refuses w/ Error frame), validation in the real setter, gate is connection auth (10.13). Scene seam keeps wui §9.9b's seven-rule inbound whitelist (untrusted-renderer model — no rung-5 analog) |
| 10.8 | Disconnect behavior? | §6.3 | **DECIDED: freeze at last value** + `Device.Remote.connected` flag + `disconnected()` signal; never break bindings |
| 10.9 | Wire format: protobuf, JSON, or other? | §7 | **DECIDED: JSON v1** (self-describing — required by QVariant-typed QML methods; worker precedent, quirk #26); protobuf deferred to MCU §11 |
| 10.10 | Channel multiplexing in v1? | §7 | **DECIDED: one WebSocket connection, logical `channel` field per frame**; log records = own channel (§6.4) |
| 10.11 | Transport: TCP only, or serial/USB too? | §7 | **DECIDED v1: `Qore.HttpServer` WebSocket** (framing/TLS/auth free, shared with wui); serial/USB is MCU-case territory (§11) |
| 10.12 | Method return values in v1, or fire-and-forget? | §6.3 | **DECIDED: always a Promise**, resolved by correlated `MethodReturn`, rejected on `error`; `.then()` chains (quirk #2) |
| 10.13 | Authentication / TLS? | §7 | **LANDED (2026-07-28, both seams)**: `HttpServer.setWebSocketAuth(fn)` evaluated inside the existing upgrade verifier + `listenTls` for wss; shipped policy is `QOREJS_REMOTE_TOKEN` (bearer header) + `QOREJS_ALLOW_ORIGIN`. Client trust via `WebSocket.open(url,{headers,caFile,insecure})` |
| 10.14 | What happens if device type changes while client connected? | §6.3 | **LANDED:** the `iface` frame carries a SHA-256 of the sent descriptor; a reconnect with a different hash logs, fires `Remote.interfaceChanged()`, closes and freezes — no hot reload (proxy types are already compiled) |
| 10.15 | InlineRegion support, or fullscreen Screen only? | — | **DECIDED for rung 5: works by construction** — client renders with the ordinary local stack, nothing remote touches placement. Rung 4: defer with the scene seam |
| 10.16 | Roadmap placement? | — | **DECIDED: rung-5 MVP first** — see "The MVP slice" above; no version pinned |
| 10.17 | Scene seam: input-owned property set per widget | §9.4 | Each widget must declare which properties local input owns |
| 10.18 | Scene seam: optimistic-echo reconciliation policy | §9.4 | **DECIDED in 020-wui.md §9.1a** (vocabulary-neutral, sync-core-owned): provenance-suppressed relay (client-originated applies not echoed back), epoch-tagged deliberate sets (server-wins; client drops pending state for older epochs), discrete events carry input-owned values in their payload |
| 10.19 | Scene seam: reconnect resync — full dump vs tree-hash delta | §9.5 | **DECIDED: full dump v1** (matches 10.6 and wui's reconnect answer — grace timeout + dumb re-dump); delta is a later optimization |
| 10.20 | Scene seam: custom C++ leaf the client lacks (measurement) | §9.7 | Empty under QML-only authoring. General answer exists: cell-relay island (rung-2 patch in the rung-4 tree). Open part is only the policy: author-in-QML / install / fixed-size / relay |

### 10.5a Multi-client on the STATE seam — root cause found (2026-07-27)

> **RESOLVED — and it was not a V4 exception.** The analysis below is kept for
> the method, but its conclusion ("a pending V4 exception no JS-level `try` can
> see") was wrong about the CAUSE. The real defect is object lifetime:
> `new HttpServer()` from JS is **JavaScriptOwnership**, and
> `serve-state-host.js` keeps the server only in a local of `main()`. Once
> nothing in JS references it, a V4 GC pass destroys it — which
>
> 1. closes its `QTcpServer`, so the listener disappears (the process stays
>    alive and idle in `exec()`, exactly as observed), and
> 2. deletes every child `JsWebSocket` wrapper **without emitting `closed`**,
>    so a JS closure still holding one throws
>    `TypeError: Property 'send' of object TypeError: Type error is not a function`
>    on the next `send()` — and that throw, escaping a NOTIFY handler, is what
>    wedges Qt signal→JS dispatch.
>
> The two peers and the hostile client are not causal; they only allocate
> enough to trigger a GC pass. Reduced to a 12-line probe with no multi-client
> and no WebSocket traffic (build a server in a function, drop the reference,
> call `gc()`): the listener is gone. This also means the bug was **never
> multi-client-only** — the shipping single-client host has it too, and passes
> only because GC happens not to run inside its test window.
>
> **Fix (landed): `GcPin` (`lib/qore-core/gc-pin.h`).** The invariant restored
> is "an object that has retained the `EventTracker` holds a live resource, and
> a live resource is not collectable" — so pin/unpin sit inside every binding's
> `retainTracker()`/`releaseTracker()` pair (`JsHttpServer`, `JsTcpServer`,
> `JsTcpSocket`, `JsUdpSocket`, `JsSslSocket`, `JsSerialPort`, `JsTimer`,
> `JsWebSocketClient`), in `JsFileSystemWatcher::syncTracker`, and around
> in-flight requests in `JsNetworkAccessManager::wrapReply`. `GcPin` remembers
> the prior ownership, so an object already `CppOwnership`'d by its creator (a
> server-side `JsWebSocket`, parented to its `JsHttpServer` — which already got
> this right) is never flipped by an unpin it did not ask for. Regression:
> `tests/test-gc-pin.js` (fails against the pre-fix build).
>
> With the fix the repro below passes end-to-end with the refusal removed and
> no host-side change.
>
> **Multi-client then LANDED on top of it** (same day, §10.5 revised): the
> refusal is gone, `serve-state-host.js` keeps a `peers` list, and the device's
> NOTIFY/signal connections are hoisted to process lifetime and fanned out —
> connecting them per peer would fire the same NOTIFY once per client and leave
> a connection behind for every client ever seen. Provenance suppression became
> per-peer (a `writer` naming the peer whose `set` is being applied; every OTHER
> peer still gets the update), and so did the log subscription — one
> `CallbackBackend` per peer, which needed a new `Log.removeBackend` (addBackend
> takes ownership, so a transient owner had no way to give it back and a server
> accumulated one dead sink per client). The peer-retiring `sendTo`/`dropPeer`
> noted at the end is in: `sendTo` catches, `dropPeer` is the single idempotent
> exit, reached from `closed` AND from a failed send — a wrapper can die without
> ever emitting `closed`, and a throw escaping a NOTIFY handler is what wedges
> dispatch. Tests: `tests/tui/test-rung5-multiclient.sh` (two concurrent proxy
> clients; a peer SIGKILLed with no close frame leaving the others streaming),
> plus the inverted assertions in `test-rung5-acl.sh` and `fixtures/rung5-wire.js`
> (which now checks cross-peer fan-out: B sees A's write, A does not).

Lifting the single-client refusal in `app/qorejs/serve-state-host.js` was
attempted as part of the §7.3 session work and **reverted**: it exposes a latent
defect that has nothing to do with the multi-peer restructure.

**Repro** (deterministic, `tests/tui/` as cwd):

1. `qorejs --serve-state ../../examples/device/device.qml 127.0.0.1:0`
2. `qorejs rung5-acl.js 127.0.0.1:<port> 4000` — the RAW hostile client, holding
   its socket open after its checks pass
3. while it holds: a second client (`--remote-state … rung5-check.qml`) — it
   passes
4. both disconnect
5. the NEXT client connects, receives `iface` + `dump`, and then the device goes
   silent: its socket is dropped and no further frame is sent or received

**What is actually broken.** The device process stays alive and its event loop
keeps running (`gdb`: idle in `QCoreApplication::exec` → `ppoll`), but **Qt
signal→JS dispatch is dead** while direct C++→`QJSValue::call` still works: the
new connection's `ws()` handler runs (it is called directly by
`JsHttpServer::dispatchWebSocket`), whereas the device's `Timer`, its property
NOTIFY handlers and `ws.message` — all signal→JS — never fire again. That is the
signature of a pending V4 exception (quirk #28's family), but no JS-level throw
is reachable from the host: wrapping every send, every NOTIFY handler, the
`ws` handler body and the close path in `try`/`catch` changes nothing, and no
`callback backend threw` / `ws handler threw` warning is emitted.

**Ruled out** (each tested by bisection): the per-peer log backends and
`Log.removeBackend`; the client-supplied `logfilter`; the hoisting of the device
NOTIFY/signal connections from per-peer to once-per-process; the per-peer
provenance suppression. Reverting to the ORIGINAL host with **only** the
`if (active) refuse` branch removed reproduces it exactly, so the trigger is
"two concurrent peers on this host", not the restructure. A minimal
`HttpServer.ws` server with a QML device, per-peer connect/disconnect and
overlapping clients does NOT reproduce, so it needs something the real host does
in addition (the hostile client's traffic is part of the recipe — two ordinary
overlapping clients are fine).

One real bug WAS found and fixed on the way (worth keeping when this is retried):
a peer whose socket wrapper died without a `closed` signal stayed in the fan-out
list, and the `TypeError` from `send`-ing on it escaped a NOTIFY handler — which
wedges dispatch on its own. Any multi-peer implementation needs a `sendTo` that
catches and retires the peer, and a `dropPeer` that is the single idempotent exit.

**Next step when this is picked up:** find the pending exception from the C++
side (instrument `QQmlEngine`/V4 `hasException` around the WebSocket and timer
dispatch paths, or run the device under a debug Qt), rather than continuing to
bisect the JS. Until then the state seam stays single-client; the SCREEN seam's
multi-client isolation (§7.3 `Session`) is unaffected and shipped.

## 11. MCU device case (separate, for reference)

For devices too small to run QML (bare-metal, RTOS, etc.):
- Device speaks the same wire protocol (nanopb on serial/USB CDC)
- Device has no QML engine — interface is defined in C structs or a `.proto`
- Client still fetches interface, builds proxies, loads QML
- Protocol may converge, but the device-side implementation is entirely different

This is documented separately because the constraints are different. The
client-side architecture (proxy, module, QML loading) is shared.

## 12. Key insights from the design exploration

Things that cost time to discover and are worth remembering:

0. **There is one mechanism: homed objects + transparent proxies (§2.1).** Every
   object has a home (the side owning its real state); cross-home references
   become streaming proxies. Visual objects home on the renderer, non-visual on
   the data owner. Every named "remote TUI" design — state seam, scene seam,
   their mixtures — is just a *home-placement + document-location policy* over
   this single distributed object graph. Don't build them as separate features.

1. **"Remote TUI" is a spectrum, not a design.** The axis is *how much semantic
   content crosses the wire*: bytes → cells → display-list → item-tree →
   data-only (§2.2). Naming the axis dissolves most of the confusion about "what
   level should the remote boundary be at." The spectrum is the *consequence* of
   where the home map puts the boundary.

   **The two transparency effects are asymmetric, not twin leaks.**
   Remote-logic *latency* (§9.4) is spectrum-wide — worst at rung 2, mitigated at
   rung 4 (local echo), absent at rung 5; so rung 4 is the cure, and the real
   rung-2↔rung-4 question is wire efficiency (§2.2). *Measurement* (§9.7) is
   rung-4-only and empty under QML-only authoring, with the cell-relay island as
   a general fallback. Transparent by default, explicit only where physics
   forbids it — in practice the small client-authoritative interaction set.

2. **Rung 4 and rung 5 are duals over document ownership.** Ship the UI tree
   (server owns the document, client is a headless renderer) vs ship only state
   (client owns the document, server is headless). Same proxy/streaming
   machinery, mirrored direction.

3. **The asymptote is QML itself.** A renderer-agnostic widget tree with
   properties/bindings/signals is what a `.qml` document already is. Don't invent
   a higher abstraction above `TuiTerminal` — the question is only *where to cut
   the QML pipeline* for the wire.

4. **The import IS the remote annotation.** No custom syntax, no pragmas, no
   attached properties needed. `import Device` expresses "these types come
   from the device" in idiomatic QML. Local vs remote is import resolution.

5. **The QMetaObject IS the IDL — and, on rung 5, the ACL.** No separate
   interface definition language. The device reflects on its own QObject types
   and streams the structure. The client reconstructs it. This works for C++
   and QML-defined types — and for `TuiItem`s in the rung-4 cut. The same
   reflection decides write access (§10.7): metaobject-writable = remotely
   writable, `readonly` = refused; the exposed type is the whole contract.

6. **`component.setData()` is the phase boundary.** All proxy types must be
   registered before this call. The two-phase load (connect → register → load)
   is not optional — it's how QML works.

7. **QML pragmas are closed.** Eight hardcoded pragmas, no extension API.
   `pragma Remote` is not viable without patching Qt. Don't revisit this.

8. **`remote: true` is unnecessary if the import carries the signal.** A
   property annotation is redundant when the module name already says it.
   The import is cleaner and more idiomatic.

9. **Device types can be pure QML.** No C++ required for simple cases.
   A QML `QtObject` with properties and signals becomes a real QObject with
   a real QMetaObject. The device can be authored entirely in QML.

10. **Rung 4 reuses the local rendering stack.** A "scene-tree terminal" is not
    a higher terminal — it is the ordinary `TuiAnsiTty → TuiTerminal → Screen`
    stack whose `Screen` is driven by a remote tree-sync instead of a local
    document. The new artifact is a scene channel, not a new render layer.

11. **In rung 4 the engine's change signals ARE the diff.** The server doesn't
    run a reconciliation algorithm — it relays `TuiItem` NOTIFY + `childEvent`
    as wire frames. Property updates are per-property; structure is per-subtree;
    both are byproducts of the QML engine already tracking changes.

12. **Rung 4 needs only the base Tui vocabulary on the client, not the app.**
    Custom components flatten to their nearest known base type because the server
    ships the *instantiated* tree. This is the concrete advantage over rung 5
    (which needs the whole document client-side).

13. **The engine's front door is the proxy factory (probed 6.8.x).** Don't
    build dynamic QMetaObjects — `QMetaObjectBuilder` is private API. Codegen
    a `.qml` proxy per `InterfaceDesc` instead: QML-declared
    functions/signals/properties all land in the runtime metaobject (§5.2
    probe), and the synthesized proxy binds, applies external writes, fires
    external signals, and forwards method calls through a relay singleton
    (§6.3 probe). "The QMetaObject IS the IDL" closes into a loop: metaobject
    → wire description → generated QML → metaobject.

14. **The transport was already in the repo.** `Qore.HttpServer` WebSocket
    gives framing, TLS (`listenTls`), and auth (`addWebSocketUpgradeVerifier`
    — wui's decided answer) for free, and makes tui-remote and wui share one
    sync channel. JSON v1 is forced anyway: QML-authored device methods are
    `QVariant`-typed, so wire values must be self-describing.

## 13. Related — the rendering-stack family

This doc is one of two consumers of `011-tui-terminal-abstraction.md`, the rendering
enabler. They split the "what drives the `Screen`?" question along two
orthogonal axes:

- **This doc — the spatial axis (local↔remote).** Consumes terminal-abstraction's
  *transport* half: `SocketAnsiTty` is rung 2 (§2.2), and rung 4's scene-tree
  sync drives a `Screen` (terminal-abstraction §3) remotely. §2.2 names the
  split: terminal-abstraction is the *vertical/local* rendering ladder; this
  doc is the *horizontal/wire* axis.
- **`done/019-tui-from-repl.md` — the temporal axis (prompt↔modal, one process).**
  Consumes only terminal-abstraction's *placement* half (Inline↔Fullscreen
  `Placement`, its §5) — purely local, no wire, not on this doc's spectrum at
  all. The two axes are independent and compose: a modal launched from the REPL
  can itself be a rung-5 view of this doc (`tui.open("dash.qml")` +
  `import Device` against a served device).

`done/005-interactive-hosting.md` item **D** ("TUI over a transport") is the join: its
remote half is this doc, its local half is `tui-from-repl`. The family diagram
lives in `done/019-tui-from-repl.md`'s Related section.


## Status record (moved from CLAUDE.md, 2026-10-04)

Verbatim copy of the CLAUDE.md "Open topics" entry, moved here to keep
CLAUDE.md short. CLAUDE.md keeps a short summary + the rules that bind new code.

- **Remote QML/TUI** — `plans/009-tui-remote.md`: "the import is the seam" —
  one QML document runs local, `--serve` (state only), or `--remote-ui`
  (renders against a remote device). The rung-5
  core design is **decided** (2026-07-16, two probes on 6.8.x): client proxies
  are **synthesized QML** codegen'd from `InterfaceDesc` (no private
  `QMetaObjectBuilder`; QML `function`s DO land in the runtime metaobject,
  `QVariant`-typed), relay singleton via `qmlRegisterSingletonInstance`;
  transport is **JSON frames over one `Qore.HttpServer` WebSocket** (framing/
  TLS/auth free, shared with wui's sync channel; protobuf deferred to MCU);
  MVP slice = `--serve`+`--remote-ui`, fixed `Device` module, single client,
  full dump, freeze-on-disconnect + `Device.Remote.connected`,
  promise-returning methods, `InterfaceDesc`-hash version guard.
  **Rung-5 POC LANDED (`examples/device/`):** proved
  the whole state seam first with a hand-written `Device` QML module
  (since replaced by codegen, see below) resolved via `$QML_IMPORT_PATH`, a headless
  device host (now `--serve-state`) exposing a real `device.qml`'s metaobject state over
  `HttpServer.ws('/device')`, and a
  transport-unaware `app.qml` (`import Tui; import Device`). All four mechanics
  green: property streaming (device NOTIFY → proxy binding), method call →
  `.then()` Promise (correlated `MethodReturn`, resolve fires from the
  `ws.message` handler so microtasks drain, quirks #4/#33), signal → `onXyz`,
  two-way write with single-client provenance suppression (device skips echoing
  the client's own write, wui §9.1a mech 1). Single-client refusal works.
  Covered by `tests/tui/test-rung5-poc.sh` (headless `rung5-check.qml` mechanics +
  buffer-TTY `fixtures/rung5-tui.qml` render).
  **`InterfaceDesc` introspection LANDED (slice 1 step 1):** `repl.interfaceOf(obj,
  includeInherited?)` serializes a whole QMetaObject to the §7 descriptor —
  `{typeName, properties:[{name,type,writable,constant,notify?,enumType?,values?,
  numbers?}], signals, methods, enums}`, arrays in declaration order (deterministic
  `JSON.stringify`, hashable for the version guard). Distinct from `schemaOf`,
  which stays on the cli field-type vocabulary: `interfaceOf` reports RAW
  metaobject type names (`QString`/`double`/`QVariant`), since mapping to a QML
  keyword is the client codegen's job. `signals` EXCLUDES property NOTIFY signals
  (implied by `properties[].notify`; emitting both would make codegen declare a
  signal beside the property that generates it), and the walk is **declared-only**
  by default (`propertyOffset`/`methodOffset`/`enumeratorOffset`) so QObject noise
  never reaches the wire — `includeInherited` opts into the full walk a C++
  wrapper needs. The device host derives its streamed-property set (by
  declared type, `QVariant` falling back to a live-value check), its signal list,
  and a **method allow-list** from it, sends `{t:"iface"}` as the first frame, and
  warns on a non-CONSTANT NOTIFY-less property. Tests:
  `tests/test-repl-interface.js`.
  **Proxy codegen + version guard LANDED (slice 1 step 2):** the client now
  SYNTHESIZES the proxy module from the `iface` frame — `lib/device-proxy.js`
  (`generateType`/`generateQmldir`/`writeModule`: metaobject type → QML keyword,
  `a0`/`a1` for moc-stripped param names, `set<Name>()` per writable property —
  a function, not a binding, or a streamed update loops back into a write; a
  device-side `readonly` property is still a writable proxy property, since the
  relay assigns it externally). **A QML object has ONE name space and a keyword
  set the device does not share**, so codegen claims names in precedence order
  (properties → signals → methods → generated setters) and DROPS whatever loses,
  recording it as a `// dropped:` line in the generated source; parameter names
  are uniquified for the same reason (a synthesized `a1` can collide with a real
  one). Dropping degrades one member; emitting a duplicate or a keyword
  (`property bool function`) fails to compile the module, and no module means no
  types and therefore no UI at all. Plus the hand-written relay `lib/device-remote.qml`
  (transport, not interface — copied verbatim into every generated module).
  the client host (now `qorejs --remote-state <host:port> <app.qml>`) does:
  connect → codegen into a `QTemporaryDir` → `addImportPath` → hand the LIVE
  socket to the relay (`Remote.adopt`, so a single-client device sees one
  connection) → load the app. Three consequences worth knowing: (a) `import
  Device` resolves at app-document COMPILE time, so a host script must precede it
  — hence the **new `addImportPath(dir)` global** (`lib/qore-runtime/import-path.*`;
  the startup import path list is otherwise fixed); (b) **no connection ⇒ no types
  ⇒ no UI** — an unreachable device exits nonzero instead of rendering (freeze on
  disconnect, §10.8, still applies once connected); (c) the relay **caches applied
  values and replays them on `register()`**, because proxies register when the app
  loads, i.e. after the connect-time dump. The device host sends the FILTERED
  projection (the client cannot reproduce the streamable test — it needs live
  values) plus `name` (the proxy type name, from the device's `objectName`; a QML
  document's own metaobject is `QObject_QML_<n>`) and `hash` (§10.14: a reconnect
  onto a changed interface logs, fires `Remote.interfaceChanged()`, closes and
  freezes — compiled proxy types cannot be regenerated in place). Tests:
  `tests/test-device-codegen.js`, `tests/tui/test-rung5-guard.sh`.
  **Binary modes LANDED (slice 1 step 3):** `qorejs --serve-state <device.qml>
  [host:port]` + `--remote-state <host:port> <app.qml>` are first-class flags
  (`runServeState`/`runRemoteState` in `app/qorejs/remote-mode.cpp`, alongside the
  screen seam's `runServe`/`runRemoteUi`, all four now sharing one
  `runEmbeddedJsHost`). The two example scripts MOVED to
  `app/qorejs/{serve,remote}-state-host.js` and are qrc-embedded; so are
  `lib/device-proxy.js` + `lib/device-remote.qml`, referenced BY PATH via
  `qt_add_resources(... BASE lib/ ...)` (one source of truth — the generator is
  still `require`d from disk by `tests/test-device-codegen.js`). Two findings
  worth keeping: (a) **the relay is copied out of qrc**, because a `qrc:`/`:/`
  require gives the module `__dirname == ":/qorejs"` — so
  `writeModule`'s `Fs.copy(__dirname + "/device-remote.qml")` is seam-agnostic
  and needed no change; the resource copy lands 0444, which makes its
  `Fs.remove`-before-copy load-bearing on a regeneration. (b) the C++
  `tracker.disableAutoQuit()` **replaced** the client script's 1-hour
  `setInterval` keep-alive. This also fixes a latent deployment hole: nothing
  installs `lib/*.js`, so before this the state seam only worked from a source
  checkout. Tests: `tests/test-qrc-require.js`, the three `test-rung5-*.sh`
  re-pointed at the flags, `tests/tui/test-remote-args.sh` extended. Docs:
  `docs/tui/15-device-state.md`.
  **Coverage + examples round:** two defects fell out of writing them. (a) **the
  `_`-prefix convention covered properties only** — the method allow-list was
  `iface.methods` verbatim, so a device's private helpers were callable by any
  peer (`proc-device.qml` published `_readText(path)`, an arbitrary-file read);
  the filter is now shared by properties/methods/signals, and only a RAW client
  can provoke it (the codegen drops `_` names), which is why
  `tests/tui/rung5-acl.js` speaks the wire by hand. (b) **the connect-time dump
  lands AFTER the app document loads** — proxies register during the load while
  the frame is in flight, so an imperative read in `Component.onCompleted` sees
  the zero value; bindings are unaffected (the relay replays on `register`), so
  it stayed invisible. Documented, not "fixed". Note `repl.interfaceOf` stays
  RAW: the `_` rule is the device host's publishing policy, not the descriptor's.
  New coverage: `test-rung5-acl.sh` (hostile raw client + single-client refusal),
  `test-rung5-reconnect.sh` (same-hash reconnect must RESUME — the guard test
  alone couldn't tell that from "refuses every reconnect"),
  `test-rung5-hostile.sh` (name collisions e2e), `test-rung5-standalone.sh`
  (binary + `qml/` copied out, run from `/` — the deployment claim),
  `fixtures/rung5-negative.qml`. Examples, each a composition test:
  `examples/device/proc-{device,app}.qml` (a real `/proc` device),
  `cli-app.qml` + `cli-tree.js` (`lib/cli.js` over a proxy — `cli.qobject`
  reflects any `Q_PROPERTY`+NOTIFY object and a generated proxy is one; only the
  write path needed an adapter, since assigning a proxy property stays
  client-side), and `local/Device/` (a hand-written module the REMOTE fixtures
  run against unchanged — the "same document runs locally" claim). `cli.verb`
  gained singleton support on the way (it was resource-only).
  **Log channel LANDED (§6.4) — slice 1 complete:** the device's log records ride
  the SAME state WebSocket (`{t:"log",rec}`), and the client narrows the
  subscription at the DEVICE with `{t:"logfilter",default,filters}`
  (`QOREJS_REMOTE_LOG`). Two new `Log` primitives carry it, and they are inverses:
  **`Log.callbackBackend(fn)`** (a deferred `LogBackend` whose sink is a JS
  function — a transport the plugin knows nothing about needs no new C++; the
  factory passes the engine in, since `QJSValue` has no public `engine()`) and
  **`Log.inject(rec)`** (a record from ANOTHER process entering the dispatch plane
  where `handler()` does — ring/stderr/backends/`logged()` — deliberately NOT
  re-emitted through `QLoggingCategory`, which would need a local category named
  after the remote's and let the local gate drop what the device chose to send).
  Client categories are `dev.`-prefixed. The relay stays transport-only: the
  client host connects its OWN `ws.message` slot beside the adopted relay.
  Two findings: shipping the device host's `▶`/`◀` frame echoes makes every frame
  log a frame (unbounded, one turn per hop) — muted per-category, plus an
  `m_inCallback` guard in `CallbackBackend`; and that category is NOT `"default"`
  but the host FILE's stem (qrc JS records get inferred too, quirk #35), so the
  mute is discovered at startup (log one record, read the ring tail) instead of
  hardcoded. `LogBackend::clearFilters()` is new (rules are additive; a per-peer
  subscription must reset). Tests: `tests/test-log-callback.js`,
  `tests/tui/test-rung5-log.sh`. Docs: `docs/tui/15-device-state.md`,
  `docs/qorejs/14-logging.md`.
  Deferred then: multi-client, TLS/auth, the same channel for the SCREEN seam
  (`--serve`/`--remote-ui`) — all three since LANDED (see below).
  **The multi-client blocker is FIXED (2026-07-27) —
  `plans/009-tui-remote.md` §10.5a.** It was never a V4 exception and never
  multi-client-specific: `new HttpServer()` is JavaScriptOwnership and
  `serve-state-host.js` holds it only in a local of `main()`, so a V4 GC pass
  destroyed the server — closing the listener and deleting every child
  `JsWebSocket` wrapper WITHOUT a `closed` signal, after which `ws.send` threw a
  `TypeError` inside a NOTIFY handler and that escaping throw wedged Qt signal→JS
  dispatch. Extra peers only supplied the allocation churn that triggered GC.
  Fix: **`GcPin` (`lib/qore-core/gc-pin.h`)** — "retained the tracker ⇒ holds a
  live resource ⇒ not collectable", applied inside every binding's
  `retainTracker`/`releaseTracker` pair (plus `JsFileSystemWatcher::syncTracker`
  and in-flight `JsNetworkAccessManager` requests); it remembers prior ownership
  so an already-`CppOwnership` server-side wrapper is never flipped. Regression:
  `tests/test-gc-pin.js`. **Multi-client LANDED on top of it** (§10.5 revised to
  shared-broadcast): the refusal is gone, `serve-state-host.js` keeps a `peers`
  list, and the device's NOTIFY/signal connections are **hoisted to process
  lifetime** and fanned out (per-peer connections would fire each NOTIFY once
  per client and leak a connection per client ever seen). Provenance suppression
  is per-peer (a `writer` naming the peer whose `set` is being applied — every
  OTHER peer still gets the update), and so is the log subscription: one
  `CallbackBackend` per peer, which needed a new **`Log.removeBackend`**
  (addBackend takes ownership, so a transient owner had no way to give it back).
  `sendTo` catches and `dropPeer` is the single idempotent exit, reached from
  `closed` AND from a failed send — a socket wrapper can die without emitting
  `closed`. Tests: `tests/tui/test-rung5-multiclient.sh`.
  The SCREEN seam's per-connection isolation (`Session`, §7.3) is unaffected.
  **Screen-seam session channel + TLS/auth + source serving LANDED (2026-07-28)**
  — one move, three deliverables. `--serve`/`--remote-ui` gained a **WebSocket
  transport, now the default** (`tcp://` opts back into the raw byte stream, kept
  for a peer that must not need the `Qore.HttpServer` plugin): a BINARY message
  carries the tty stream, a TEXT message the state seam's control vocabulary. The
  §7.1 framing rides unchanged inside the binary messages, so **`lib/tui` did not
  change at all** — the new piece is `WebSocketDevice`
  (`lib/qt-bindings/httpserver/web-socket-device.*`), a `QIODevice` view of a
  socket's binary channel handed to a `Session` as `ttyDevice` while the HOST
  keeps the socket, which is why the control channel needed no `Session` plumbing
  and no new `Screen` forwarders. On top of it: (a) the **log channel** (§6.4),
  opt-in via `QOREJS_SERVE_LOG` because `LogCore` is process-global — one engine
  per client, but a record carries no session identity, so a subscriber sees
  EVERY session's records (a disclosure between clients; true attribution would
  need a `LogRecord` origin field, not built); (b) **TLS** on both seams via the
  existing `listenTls` (`QOREJS_TLS_CERT`/`_KEY`) plus a new client-side
  `WebSocket.open(url, {headers, caFile, insecure})` — a credential belongs in a
  handshake header, never a URL; (c) **auth** as one hook,
  `HttpServer.setWebSocketAuth(fn)`, evaluated inside the EXISTING upgrade
  verifier, so a refused peer never reaches a socket wrapper, an engine or a
  `Session`; shipped policy is a bearer token (`QOREJS_REMOTE_TOKEN`) + an
  `Origin` allow-list (`QOREJS_ALLOW_ORIGIN`); (d) **source serving** (§10.3) —
  `--remote-state host:port` with NO document asks `{t:"srcget"}` and runs the
  reply, over the socket rather than `serveStatic` (an HTTP route would need its
  own auth check and TLS trust path). One finding worth keeping:
  `discoverOwnCategory` CANNOT be shared verbatim between hosts — the category is
  inferred from the emitting frame's file (quirk #35), so the probe must be a
  closure defined in the calling host; extracting it put the host's narration back
  on the wire. Shared halves live in `app/qorejs/remote-shared.js` (qrc). Tests:
  `tests/test-httpserver-{wsdevice,wsauth}.js`,
  `tests/tui/test-serve-{ws,log}.sh`, `test-remote-{auth,tls}.sh`,
  `test-rung5-source.sh`.
  **Per-session log attribution LANDED (2026-07-28)** — closes the screen seam's
  cross-tenant disclosure (one process-global `LogCore`, one engine per client).
  `LogRecord` gained an `origin`, stamped when a host opts in via
  `Log.trackOrigins(true)` — which `serve-host.js` now does UNCONDITIONALLY at
  startup, not inside the `QOREJS_SERVE_LOG` branch: gating it on the wire
  channel left an on-screen `LogView` unscoped in the default configuration
  (`Log.origin` empty ⇒ inert filter ⇒ every pane showed every client), the
  regression `tests/tui/test-serve-logview.sh` now pins; a per-peer backend narrows with
  `LogBackend::setOriginFilter` — kept OUT of `LogFilter` and NOT reset by
  `clearFilters()`, because the category rules are the peer's subscription while
  the origin is the host's containment. The mechanism worth remembering: the
  origin reaches the emission path as a **plain dynamic property**, so
  `qore-runtime` still does not link the dlopen'd host-portable `Log` plugin —
  `JsSession::setOrigin` writes `logOrigin` on the session's `QQmlEngine` and a
  qApp event filter in `LogCore` reads it off `qmlEngine(receiver)` before each
  delivery (the only thing that covers ASYNC records — a Timer/signal/promise
  callback has no host frame), while an RAII `OriginScope` parks the name on a
  qApp property around direct `load`/`evaluate`/`invoke` calls, which have no
  event at all. The INPUT path needed a third scope (found by writing the
  example, not by review): a served `Screen`'s `ttyDevice` is the HOST's socket,
  so a key handler's records were attributed to the host and silently dropped —
  `load()` now brackets the `readyRead` of any `QIODevice` initial property,
  connecting set-scope BEFORE the document exists and restore-scope after (Qt
  runs slots in connection order). Remaining limit is lossy, never leaky: a
  record emitted during an event delivered to some other host-owned object is
  attributed to the host. Test: `tests/tui/test-serve-origin.sh`. The same leak existed one layer up:
  **`LogView` binds `Log.history()`, the PROCESS ring, not a backend**, so a
  viewer inside a served document saw every other tenant; it gained
  `originFilter`, defaulting to the new per-engine `Log.origin` (a QML singleton
  is per-engine, so a served document reads its OWN session's name; empty — hence
  inert — in a single-engine host or with tracking off). Test:
  `tests/tui/test-logview-origin.sh` (headless, `QOREJS_TTY=buffer`, asserts on
  the view's `rows` so it needs no pty/pyte — note a fixture that calls
  `Log.muteChain(true)` also mutes its own `print`). Example:
  `examples/tui/remote-logview.qml` — a served TUI with its own log pane, which
  is where a log viewer has to live on THIS seam (the `--remote-ui` client is a
  dumb ANSI renderer with no local widget tree); it needs no env var, since
  `QOREJS_SERVE_LOG` governs only the WIRE channel.
  **`test-rung5-multiclient.sh` flake FIXED (2026-07-28) — it was the fixture,
  not the seam.** `ledOn` is one property on one shared device object and
  `toggleLed()` mutates it, so `rung5-check.qml`'s `toggleLed() === true` +
  read-back assertions assume exclusive ownership; two peers interleave and the
  second one back legitimately gets `false`. The device executed both calls and
  each peer got its own call's value — nothing lost, nothing misrouted (the
  earlier "connect/reply race" diagnosis was wrong). Rule: **a multi-client test
  may only assert peer-LOCAL invariants** — shared read-only state and broadcasts
  are fine, mutating shared device state is not. New
  `tests/tui/rung5-check-concurrent.qml` keeps stream+signal and swaps the method
  mechanic to `echo(token,"x")` with a per-peer random token (pure, and a
  stronger check: a misrouted or miscorrelated reply now fails it);
  `rung5-check.qml` keeps toggle/write for the single-client tests.
  **Per-peer authorization LANDED on the STATE seam (2026-07-29) —
  `plans/021-remote-authz.md` §1–§5:** in-band `hello`/`welcome` identity (the device
  withholds `iface` until the peer identifies), a deployment principal table
  (`QOREJS_REMOTE_TOKENS` env / `QOREJS_REMOTE_ACL` JSON, principal == role), and
  a document `_acl` (member → required role, string/array/`{read,write,signal,
  call}` object form; flat roles, no hierarchy; `_authorize` escape hatch narrows
  only). Four enforcement points: per-principal `iface` projection (+ projected
  `hash`), NOTIFY/signal fan-out filter, inbound `set`/`call` re-check (read-
  denied ⇒ hidden; write/exec-denied-on-readable ⇒ `{t:"error",code:"forbidden",
  name}`), and the per-peer `logfilter` clamped to the principal's category grant.
  `srcget` is its own `src` capability. Zero-config + legacy single-token paths
  unchanged (full surface, no `hello` wait). The client presents its credential
  in-band as `{t:"hello",token,proto:1}` (ignored by a non-authz host). Tests:
  `tests/tui/rung5-authz.js` + `rung5-authz-log.js` (raw-wire, per-role) under
  `tests/tui/test-rung5-authz{,-log}.sh`; fixture `fixtures/device-authz.qml`.
  **Review follow-ups (2026-07-30), four of them security-relevant.** (a) The
  principal table was a plain `{}` keyed by the peer's token, so a token of
  `constructor`/`toString`/`__proto__` hit an INHERITED member: truthy ⇒ welcomed
  with an undefined role, hello timeout cleared, and a log backend attached with
  an undefined (⇒ unrestricted) grant — an unauthenticated peer receiving the
  device's whole log stream, verified live. The table is now null-prototype and
  every resolution goes through `shared.lookupPrincipal` (own-property + shape
  check). (b) The `@` full-surface principal was documented but never created,
  and the two layers are independent — `QOREJS_REMOTE_TOKENS` alone installs NO
  upgrade gate, while adding `QOREJS_REMOTE_TOKEN` for the gate then rejected
  every peer at `hello`. The legacy token is now admitted as `@` when it sits
  beside the table, and since the gate secret is SHARED it cannot also name a
  peer: a client sends it in the header and its identity in the new
  `QOREJS_REMOTE_PRINCIPAL_TOKEN` (defaults to the old var). Host warns when
  authz runs with no upgrade gate. (c) A grant glob's `.` was unescaped, so
  `dev.net` covered `devXnet` — over-grant, the leak direction. (d) The per-role
  projection cache froze a dynamic `_authorize` at first connect while the other
  three enforcement points stayed live; the cache is now disabled when the
  document defines one. Plus: enums are projected like readable members
  (`iface.enums` used to reach every role), `_acl` lookups are own-property,
  malformed principal entries warn instead of vanishing, and unidentified peers
  are capped (`QOREJS_MAX_PENDING`, default 8). One test-harness trap found on
  the way: `exit(1)` is DEFERRED (quirk #7), so a raw-wire client that did not
  `return` after it still printed its `ALL PASS` line and the shell grep read a
  false green — that is what hid (c). New coverage: `proto` mode (prototype-key
  token), the gated/`@` combined config, the near-miss category grant.
  **SCREEN-seam authorization LANDED (2026-08-05, `plans/021-remote-authz.md` §6).**
  The screen seam has no metaobject to gate, so identity arrives as a `hello`
  TEXT frame (the same `{t:"hello",token,proto:1}` the state seam uses, ignored
  by a non-authz host), resolved through the shared `lookupPrincipal`; the host
  withholds the `Session` until hello (pending cap `QOREJS_MAX_PENDING`, 5 s
  timeout), then `Session.load`s it with `principal` as an initial property (a
  document branches on it during creation) and an optional `principal → app.qml`
  map (`QOREJS_SERVE_DOCS` env / `doc` field on a `QOREJS_REMOTE_ACL` JSON entry,
  JSON supersedes env, unmapped ⇒ argv fallback). The principal's category grant
  clamps the `QOREJS_SERVE_LOG` channel via the same seam-agnostic
  `attachLogBackend`/`applyLogFilter`. `tcp://` is refused under authz — it
  bypasses `HttpServer`/`installAuth` entirely, so it carries neither a hello nor
  an upgrade gate. The client (`remote-client.qml`) sends hello in `onLink`
  before the §7.1 binary handshake; the host consumes the buffered binary
  (`0x03` + keys) once the session exists. Tests:
  `tests/tui/test-serve-authz{,-doc,-log}.sh` (+ `fixtures/serve-authz-{app,
  doc-a,doc-b}.qml`, `serve-authz-client.js`).
  Still deferred: finer-than-role (§7 — revocation, audit trail, rate limiting
  beyond the pending cap).
