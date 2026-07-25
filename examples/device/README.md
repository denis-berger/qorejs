# Rung-5 device-state seam — POC

A working proof of `plans/tui-remote.md` **rung 5**: one QML document runs on the
**client**, and only device *state* — property values, signal emissions, method
calls/returns, property writes — crosses a WebSocket. `import Device` is the
seam. The same `app.qml` would run locally against a real `Device` module; local
vs remote is a deployment choice, not a code change.

This POC hand-writes the proxy module (Phase 2 codegens it from an introspected
`InterfaceDesc`). It needs **no C++ and no rebuild** — the `Device` module
resolves via `$QML_IMPORT_PATH` and the transport is the existing
`Qore.HttpServer` WebSocket.

## Layout

| File | Role |
|------|------|
| `device.qml` | The real device (a `QtObject` with properties/signal/methods). Runs on the server. |
| `serve-state.js` | Server host: loads `device.qml` headless, exposes its state over `HttpServer.ws('/device')`. |
| `proxy/Device/Remote.qml` | `pragma Singleton` relay: owns the client WebSocket, applies inbound state, forwards calls/writes. `Device.Remote`. |
| `proxy/Device/SystemInfo.qml` | Hand-written proxy mirroring `device.qml`'s metaobject surface. |
| `app.qml` | The user document: `import Tui; import Device` — transport-unaware. |

## Run

Two terminals. Server first (headless, no UI):

```bash
qorejs examples/device/serve-state.js examples/device/device.qml 127.0.0.1:4242
```

Client (renders the TUI on *your* terminal, drives the remote device):

```bash
QML_IMPORT_PATH=$PWD/examples/device/proxy \
  qorejs examples/device/app.qml 127.0.0.1:4242
```

You'll see the streamed `cpuTemperature` tick, an `ALARM` line when it crosses
80 °C (a relayed signal), and a **Toggle LED** button whose `.then()` resolves on
the device's `MethodReturn`. `Tab`/`Enter` toggles; `q` or `Ctrl-C` quits.

## Wire protocol (JSON text frames)

```
down (device -> client):
  {"t":"iface","id":0,"iface":{...}}         the InterfaceDesc, first frame
  {"t":"dump","id":0,"props":{...}}          full snapshot on connect
  {"t":"prop","id":0,"name":"...","value":…} a streamed property change
  {"t":"sig","id":0,"name":"...","args":[…]} a relayed signal
  {"t":"ret","rid":N,"value":…,"error":""}   a method return
  {"t":"error","msg":"..."}                  e.g. second client refused
up (client -> device):
  {"t":"call","rid":N,"id":0,"method":"...","args":[…]}
  {"t":"set","id":0,"name":"...","value":…}
```

`iface` is `repl.interfaceOf(device)` — the device's whole QMetaObject
(`{typeName, properties, signals, methods, enums}`, `plans/tui-remote.md` §7).
It is what a client compiles a proxy from; the hand-written POC proxy ignores it
(unknown frame types fall through `Remote.qml`'s dispatch). The same descriptor
bounds the server: only its `methods` are callable and only writable streamed
properties accept a `set`.

Two-way writes use single-client **provenance suppression** (the device skips
echoing the change caused by the client's own write, `wui.md` §9.1a mechanism 1).

## Tests

`tests/tui/test-rung5-poc.sh` — headless seam mechanics (`rung5-check.qml`) plus
a buffer-TTY render check (`tests/tui/fixtures/rung5-tui.qml`), both against a
live `serve-state.js`.

## Not yet (Phase 2)

Client-side proxy **codegen** off the `iface` frame (replaces the hand-written
`SystemInfo.qml`); first-class `qorejs --serve-state` /
`--remote-state` binary modes; multi-client / broadcast; version guard; TLS/auth.
See `plans/tui-remote.md` §10.
