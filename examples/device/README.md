# Rung-5 device-state seam

A working proof of `plans/009-tui-remote.md` **rung 5**: one QML document runs on the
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
| `app.qml` | The user document: `import Tui; import Device` — transport-unaware. |
| `proc-device.qml` | A **non-synthetic** device: real `/proc` + `/sys` vitals (uptime, load, memory, thermal). |
| `proc-app.qml` | Dashboard for it — memory bar, freeze banner, a `refresh()` method call. |
| `cli-tree.js` | A hierarchical-CLI model over the device proxy (`lib/cli.js` + `cli.qobject`). |
| `cli-app.qml` | The interactive shell front-end for it: `print` / `set` / a `toggle` verb. |
| `local/Device/` | A hand-written LOCAL module with the same interface — runs `app.qml` with no server. |
| `../../app/qorejs/serve-state-host.js` | `--serve-state`: loads `device.qml` headless, exposes its state over `HttpServer.ws('/device')`. Embedded in the binary. |
| `../../app/qorejs/remote-state-host.js` | `--remote-state`: connects, codegens the `Device` module, then loads the app document. Embedded in the binary. |
| `../../lib/device-proxy.js` | The generator: `InterfaceDesc` -> proxy QML + `qmldir`. |
| `../../lib/device-remote.qml` | `pragma Singleton` relay (hand-written: transport, not interface). `Device.Remote`. |

## Run

Two terminals. Server first (headless, no UI):

```bash
qorejs --serve-state examples/device/device.qml 127.0.0.1:4242
```

Client (renders the TUI on *your* terminal, drives the remote device):

```bash
qorejs --remote-state 127.0.0.1:4242 examples/device/app.qml
```

You'll see the streamed `cpuTemperature` tick, an `ALARM` line when it crosses
80 °C (a relayed signal), and a **Toggle LED** button whose `.then()` resolves on
the device's `MethodReturn`. `Tab`/`Enter` toggles; `q` or `Ctrl-C` quits.

`QOREJS_PROXY_DUMP=<dir>` writes the generated sources somewhere readable:

```bash
QOREJS_PROXY_DUMP=/tmp/gen qorejs --remote-state 127.0.0.1:4242 examples/device/app.qml
cat /tmp/gen/Device/SystemInfo.qml
```

Both halves are **binary modes**, not scripts: the two host documents and the
generator are embedded in `qorejs` as Qt resources, so an installed binary needs
no source tree. See [`docs/tui/15-device-state.md`](../../docs/tui/15-device-state.md).

Note why a host process exists at all: `import Device` resolves when the app document is
*compiled*, so the proxies must exist before it loads. A consequence — no
connection means no types, hence no UI: an unreachable device exits nonzero
instead of rendering. Freeze-on-disconnect (§10.8) applies once connected.

## The same document, locally

`local/Device/` is a hand-written module offering the interface the client would
otherwise generate, so the *unchanged* app runs with no server at all:

```bash
QML_IMPORT_PATH=examples/device/local qorejs examples/device/app.qml
```

Two rules make a local module substitutable for a generated one: methods return
**Promises** (remotely a call is a round trip, so callers write `.then(...)`),
and writes go through **`set<Name>()`** (the proxy exposes a setter, not a
writable binding — a binding would echo every streamed update back as a write).
`tests/tui/test-rung5-local.sh` runs the same remote fixtures against it, so the
two shapes cannot drift apart quietly.

## A real device, and a shell for it

`proc-device.qml` publishes actual host vitals; `proc-app.qml` renders them:

```bash
qorejs --serve-state examples/device/proc-device.qml 0.0.0.0:4242   # on the box
qorejs --remote-state <box>:4242 examples/device/proc-app.qml       # here
```

It is also the example that shows **the metaobject is the ACL**: everything the
document declares is network-reachable, so its private helpers are `_`-prefixed
(properties *and* methods — a published `_readText(path)` would be an
arbitrary-file read for any client), and there is deliberately no general-purpose
method at all.

`cli-app.qml` puts the [hierarchical CLI](../../plans/018-hierarchical-cli.md) over
the same proxy — `cli.qobject` reflects a schema from any object with
`Q_PROPERTY` + NOTIFY, and a generated proxy is one:

```bash
qorejs --remote-state 127.0.0.1:4242 examples/device/cli-app.qml
/system/device> print            # live remote state, schema reflected
/system/device> set ledOn=true   # -> `set` frame -> device
/system/device> toggle           # custom verb -> remote method call
```

The one place it needs help is the write path: assigning a proxy property would
change only the client's copy, so `cli-tree.js` swaps the backend's `update` to
call the generated setter.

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
enums}`, `plans/009-tui-remote.md` §7) **filtered to what the server exposes** — the
client generates its proxy from exactly that and could not reproduce the filter
itself (deciding whether a `QVariant` property is streamable needs live values).
The same descriptor bounds the server: only its `methods` are callable and only
writable streamed properties accept a `set`. `name` is the proxy type name (a QML
document's own metaobject is called `QObject_QML_<n>`, so the device names itself
via `objectName`); `hash` is the §10.14 version guard — a client that reconnects
to a device whose interface changed refuses to keep running (its proxy types are
already compiled) and fires `Device.Remote.interfaceChanged()`.

Two-way writes use **provenance suppression** (the device does not echo an accepted
value back to the peer that wrote it, `020-wui.md` §9.1a mechanism 1); the writer's
proxy takes the value at once. It is told about other properties the write changed,
and about the written one if the device ended up with a different value. Several
clients are served at once, sharing one device object, so the suppression is
per-peer: everyone else sees the update.

## Tests

- `tests/test-device-codegen.js` — the generator: type mapping, setter naming,
  arg-name synthesis, plus a real compile of the generated module.
- `tests/tui/test-rung5-poc.sh` — headless seam mechanics (`rung5-check.qml`), a
  buffer-TTY render check (`fixtures/rung5-tui.qml`), and the negative shape
  (`fixtures/rung5-negative.qml`: rejected call, no setter for a readonly
  property, non-streamable property absent) against a live server.
- `tests/tui/test-rung5-write.sh` — what a writing client ends up with: derived,
  clamped, rounded and refused values, on the wire and in the proxies.
- `tests/tui/test-rung5-evil.sh` — a hostile device cannot run code, write files or
  reach `Object.prototype` on the client.
- `tests/tui/test-rung5-lifecycle.sh` — wire behaviors, disconnect cleanup,
  freeze, pending-call reject, unreachable device.
- `tests/tui/test-rung5-guard.sh` — the version guard across a reconnect;
  `test-rung5-reconnect.sh` — the same-hash reconnect that must RESUME.
- `tests/tui/test-rung5-acl.sh` — a raw-wire hostile client (`rung5-acl.js`):
  undeclared/internal methods, dropped and read-only property writes, malformed
  frames, plus a well-behaved client served alongside the hostile one.
- `tests/tui/test-rung5-multiclient.sh` — two concurrent proxy clients, and a
  peer killed without a close frame leaving the others untouched.
- `tests/tui/test-rung5-hostile.sh` — name collisions end-to-end
  (`fixtures/device-hostile.qml`): a device method taking the generated setter's
  name, parameters rewritten and uniquified.
- `tests/tui/test-rung5-standalone.sh` — both halves from a copied binary, run
  outside the source tree (the embedded generator/relay claim).
- `tests/tui/test-rung5-local.sh` — the remote fixtures against `local/Device/`;
  `test-rung5-proc.sh` — the real `/proc` device; `test-rung5-cli.sh` — the CLI.

## Not yet

Multi-client / broadcast; log channel over the session; TLS/auth.
See `plans/009-tui-remote.md` §10.
