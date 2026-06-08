# Remote QML/TUI — distributed architecture design

> **Status: design exploration.** Nothing implemented. All open questions below
> are genuinely undecided. This document exists so future-us remembers what we
> talked through and where the seams are.

A working document for a future where a QoreJS client renders a TUI locally
while object state lives on a remote device — and the same QML document works
both locally and remotely with zero code changes.

## 1. Problem statement

A device (e.g., RPi CM4 running Buildroot) exposes hardware state — CPU
temperature, GPIO, system info. Today, you SSH in and run `qorejs app.qml`
to get a TUI. But sometimes you want the TUI on your laptop, talking to the
device over the network, without SSH.

The developer writes **one QML document**. It works three ways:

```
$ qorejs app.qml                         # local: TUI + state on this machine
device$  qorejs --serve app.qml           # device serves state, no TUI
client$  qorejs --remote-ui device:4242   # client renders TUI, state from device
```

A separate concern (lower priority): MCU-class devices with no QML engine,
where the protocol talks directly to a nanopb endpoint. Not covered here;
see §9.

## 2. Core model — "the import is the seam"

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

## 3. What the engine requires (hard constraints)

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

## 4. The Device module

The device-side types that get exposed remotely. Could be authored in C++
or QML.

### 4.1 C++ types (always works)

Normal QObjects with `Q_PROPERTY`, `Q_INVOKABLE`, signals. Registered as a
QML module via `qmlRegisterType` or `QML_ELEMENT`. The QMetaObject is fully
introspectable — properties, signals, methods, enums, all of it.

### 4.2 QML types (preferred for developer ergonomics)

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

**Open question (§8.1):** QML `function` declarations may not reliably appear
as `Q_INVOKABLE` in the generated QMetaObject across all Qt compilation paths
(runtime JIT vs qmltc). If they don't, remote method calls from QML-defined
types need a workaround (e.g., property-as-command pattern, or a C++ shim).

### 4.3 Module layout

Follows the existing pattern (cf. `TuiQml` module): a directory of `.qml`
files registered via `qt_add_qml_module` or as file-backed QML types. The
`--serve` endpoint loads them into a headless engine and exposes them.

**Open question (§8.2):** Is `Device` a fixed module name, or can the
developer define multiple named modules (`import MyRobot`, `import Sensors`)?
This affects how `--remote-ui` discovers which module to fetch.

## 5. Architecture — the two sides

### 5.1 Device side (`--serve`)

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
         ├─ Accept method calls → invoke on real object → return result
         ├─ Accept property writes → setProperty on real object
         └─ Serve interface descriptions on request
```

The `--serve` mode does **not** load `app.qml`. It doesn't render. It's a
headless QoreJS process that owns the device state and talks the wire
protocol.

**Open question (§8.3):** Does `--serve` also serve the QML source file(s)?
If yes, the client can do `qorejs --remote-ui device:4242` without needing
the file locally. If no, the client needs `app.qml` on disk.

**Open question (§8.4):** Can the device serve AND run a local TUI
simultaneously? (e.g., SSH session shows TUI, remote client also connected.)
This affects whether `--serve` is exclusive with local rendering.

**Open question (§8.5):** Multiple clients connecting to one `--serve`?
If yes, does each get its own object instances, or shared state with
broadcast updates?

### 5.2 Client side (`--remote-ui`)

```
Phase 1: connect and discover
    ├─ TCP connect to device
    ├─ Fetch interface descriptions
    └─ Build proxy QObjects (dynamic QMetaObject per type)

Phase 2: register module
    └─ qmlRegisterType for each proxy → "Device" QML module

Phase 3: load QML
    ├─ component.setData(qmlSource)
    │     SystemInfo resolves → proxy type ✓
    │     sysInfo.cpuTemperature resolves → proxy property ✓
    ├─ component.create()
    └─ app runs — TUI renders locally, proxy properties sync over wire
```

### 5.3 Proxy QObject behavior

A proxy is a QObject whose QMetaObject mirrors the device type. At runtime:

- **Property read**: returns cached value (last update from device).
- **Property write**: sends `PropertyUpdate` to device; device applies it.
- **Signal emission**: device sends `SignalEmission`; proxy fires the signal
  locally so QML `onXyz` handlers fire.
- **Method call**: sends `MethodCall` to device; device invokes on real
  object; returns `MethodReturn`.

**Open question (§8.6):** Initial state — full property dump on connect, or
lazy per-property? Full dump is simpler; lazy saves bandwidth if the client
only uses a few properties.

**Open question (§8.7):** Bidirectional property writes. Can the client write
to any device property? Some? Read-only? This has security implications.

**Open question (§8.8):** Disconnect behavior. What happens to proxy
properties when the connection drops? Freeze at last value? Error state?
Break bindings?

## 6. Wire protocol

**Open question (§8.9):** Protobuf/nanopb (compact, binary, shared with MCU
case) vs JSON (debuggable, no schema compilation) vs something else?

**Open question (§8.10):** Is channel multiplexing in scope for v1, or is a
single TCP connection with sequential frames enough?

Proposed frame structure (subject to all above being undecided):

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
    }
}

message PropertyUpdate {
    uint32 object_id = 1;
    string property  = 2;
    oneof value {
        string s    = 3;
        int64  i    = 4;
        double d    = 5;
        bool   b    = 6;
        bytes  raw  = 7;
    }
}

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
}
```

## 7. What this is NOT

- **Not a remote display protocol** (VNC/SPICE for TUI). The client runs a
  real QML engine with real TUI widgets. Only the data objects are remote.
- **Not Qt Remote Objects.** Similar model (source/replica), but QtRO is a
  heavy separate module. This is a lightweight protocol purpose-built for
  QoreJS, leveraging the fact that both sides speak QML natively.
- **Not requiring code changes to existing QML.** Local mode is identical to
  today. The `Device` import is the only addition.
- **Not the MCU case.** That's a different host (nanopb, no QML engine on
  device). The protocol might converge, but the design is separate.

## 8. Open questions

Indexed for cross-reference from sections above.

| # | Question | Affects | Notes |
|---|----------|---------|-------|
| 8.1 | QML `function` → QMetaObject reliability? | §4.2 | May need workaround for remote methods on QML-defined types |
| 8.2 | Fixed `Device` module name or configurable? | §4.3 | Developer ergonomics vs implementation simplicity |
| 8.3 | Does `--serve` serve QML source too? | §5.1 | Client needs file locally or not |
| 8.4 | Serve + local TUI simultaneously? | §5.1 | Useful for debugging; architecturally possible since state is independent of rendering |
| 8.5 | Multiple clients per `--serve`? | §5.1 | Shared state + broadcast, or isolated sessions |
| 8.6 | Initial state: full dump or lazy? | §5.3 | Full dump simpler; lazy saves bandwidth |
| 8.7 | Bidirectional property writes? | §5.3 | Client → device, device → client, or both? Security implications |
| 8.8 | Disconnect behavior? | §5.3 | Freeze / error / break bindings |
| 8.9 | Wire format: protobuf, JSON, or other? | §6 | Protobuf shared with MCU; JSON debuggable |
| 8.10 | Channel multiplexing in v1? | §6 | Single TCP stream vs multiplexed channels |
| 8.11 | Transport: TCP only, or serial/USB too? | §6 | MCU case needs serial; QoreJS case is TCP |
| 8.12 | Method return values in v1, or fire-and-forget? | §5.3 | Async return needs request/response correlation |
| 8.13 | Authentication / TLS? | §6 | Embedded LAN may not need it; internet-facing would |
| 8.14 | What happens if device type changes while client connected? | §5.3 | Hot reload? Disconnect + reconnect? Error? |
| 8.15 | InlineRegion support, or fullscreen Screen only? | — | InlineRegion has no alt-screen; probably works the same |
| 8.16 | Roadmap placement? | — | After v0.11? MVP subset? |

## 9. MCU device case (separate, for reference)

For devices too small to run QML (bare-metal, RTOS, etc.):
- Device speaks the same wire protocol (nanopb on serial/USB CDC)
- Device has no QML engine — interface is defined in C structs or a `.proto`
- Client still fetches interface, builds proxies, loads QML
- Protocol may converge, but the device-side implementation is entirely different

This is documented separately because the constraints are different. The
client-side architecture (proxy, module, QML loading) is shared.

## 10. Key insights from the design exploration

Things that cost time to discover and are worth remembering:

1. **The import IS the remote annotation.** No custom syntax, no pragmas, no
   attached properties needed. `import Device` expresses "these types come
   from the device" in idiomatic QML. Local vs remote is import resolution.

2. **The QMetaObject IS the IDL.** No separate interface definition language.
   The device reflects on its own QObject types and streams the structure.
   The client reconstructs it. This works for both C++ and QML-defined types.

3. **`component.setData()` is the phase boundary.** All proxy types must be
   registered before this call. The two-phase load (connect → register → load)
   is not optional — it's how QML works.

4. **QML pragmas are closed.** Eight hardcoded pragmas, no extension API.
   `pragma Remote` is not viable without patching Qt. Don't revisit this.

5. **`remote: true` is unnecessary if the import carries the signal.** A
   property annotation is redundant when the module name already says it.
   The import is cleaner and more idiomatic.

6. **Device types can be pure QML.** No C++ required for simple cases.
   A QML `QtObject` with properties and signals becomes a real QObject with
   a real QMetaObject. The device can be authored entirely in QML.

7. **Remote rendering (thin client) is a different problem.** If the client
   doesn't run QML at all, it's a cell-buffer relay. That's simpler but
   less flexible. Our model is a fat client with local rendering.
