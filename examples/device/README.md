# Rung-5 device-state seam

A working proof of `plans/tui-remote.md` **rung 5**: one QML document runs on the
**client**, and only device *state* — property values, signal emissions, method
calls/returns, property writes — crosses a WebSocket. `import Device` is the
seam. The same `app.qml` would run locally against a real `Device` module; local
vs remote is a deployment choice, not a code change.

The client **generates** the proxy module at connect time from the device's
`InterfaceDesc` (`repl.interfaceOf`, sent as the first frame): synthesized QML,
not a dynamic QMetaObject — `QMetaObjectBuilder` is private Qt API, while
QML-declared members do land in the runtime metaobject. Transport is the existing
`Qore.HttpServer` WebSocket.

## Layout

| File | Role |
|------|------|
| `device.qml` | The real device (a `QtObject` with properties/signal/methods). Runs on the server. |
| `serve-state.js` | Server host: loads `device.qml` headless, exposes its state over `HttpServer.ws('/device')`. |
| `remote-state.js` | Client host: connects, codegens the `Device` module, then loads the app document. |
| `app.qml` | The user document: `import Tui; import Device` — transport-unaware. |
| `../../lib/device-proxy.js` | The generator: `InterfaceDesc` -> proxy QML + `qmldir`. |
| `../../lib/device-remote.qml` | `pragma Singleton` relay (hand-written: transport, not interface). `Device.Remote`. |

## Run

Two terminals. Server first (headless, no UI):

```bash
qorejs examples/device/serve-state.js examples/device/device.qml 127.0.0.1:4242
```

Client (renders the TUI on *your* terminal, drives the remote device):

```bash
qorejs examples/device/remote-state.js 127.0.0.1:4242 examples/device/app.qml
```

You'll see the streamed `cpuTemperature` tick, an `ALARM` line when it crosses
80 °C (a relayed signal), and a **Toggle LED** button whose `.then()` resolves on
the device's `MethodReturn`. `Tab`/`Enter` toggles; `q` or `Ctrl-C` quits.

`QOREJS_PROXY_DUMP=<dir>` writes the generated sources somewhere readable:

```bash
QOREJS_PROXY_DUMP=/tmp/gen qorejs examples/device/remote-state.js 127.0.0.1:4242 examples/device/app.qml
cat /tmp/gen/Device/SystemInfo.qml
```

Note the host script: `import Device` resolves when the app document is
*compiled*, so the proxies must exist before it loads. A consequence — no
connection means no types, hence no UI: an unreachable device exits nonzero
instead of rendering. Freeze-on-disconnect (§10.8) applies once connected.

## Wire protocol (JSON text frames)

```
down (device -> client):
  {"t":"iface","id":0,"name":"SystemInfo","hash":"…","iface":{…}}  first frame
  {"t":"dump","id":0,"props":{...}}          full snapshot on connect
  {"t":"prop","id":0,"name":"...","value":…} a streamed property change
  {"t":"sig","id":0,"name":"...","args":[…]} a relayed signal
  {"t":"ret","rid":N,"value":…,"error":""}   a method return
  {"t":"error","msg":"..."}                  e.g. second client refused
up (client -> device):
  {"t":"call","rid":N,"id":0,"method":"...","args":[…]}
  {"t":"set","id":0,"name":"...","value":…}
```

`iface` is `repl.interfaceOf(device)` (`{typeName, properties, signals, methods,
enums}`, `plans/tui-remote.md` §7) **filtered to what the server exposes** — the
client generates its proxy from exactly that and could not reproduce the filter
itself (deciding whether a `QVariant` property is streamable needs live values).
The same descriptor bounds the server: only its `methods` are callable and only
writable streamed properties accept a `set`. `name` is the proxy type name (a QML
document's own metaobject is called `QObject_QML_<n>`, so the device names itself
via `objectName`); `hash` is the §10.14 version guard — a client that reconnects
to a device whose interface changed refuses to keep running (its proxy types are
already compiled) and fires `Device.Remote.interfaceChanged()`.

Two-way writes use single-client **provenance suppression** (the device skips
echoing the change caused by the client's own write, `wui.md` §9.1a mechanism 1).

## Tests

- `tests/test-device-codegen.js` — the generator: type mapping, setter naming,
  arg-name synthesis, plus a real compile of the generated module.
- `tests/tui/test-rung5-poc.sh` — headless seam mechanics (`rung5-check.qml`) plus
  a buffer-TTY render check (`fixtures/rung5-tui.qml`) against a live server.
- `tests/tui/test-rung5-lifecycle.sh` — wire behaviors, disconnect cleanup,
  freeze, pending-call reject, unreachable device.
- `tests/tui/test-rung5-guard.sh` — the version guard across a reconnect.

## Not yet

First-class `qorejs --serve-state` / `--remote-state` binary modes; multi-client /
broadcast; log channel over the session; TLS/auth. See `plans/tui-remote.md` §10.
