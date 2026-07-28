# Device State Over a Network — `--serve-state` / `--remote-state`

The [previous chapter](14-remote.md) streams the **screen**: the device renders
and the wire carries ANSI. This chapter cuts the other way — the wire carries
**state**, and the client renders locally:

```bash
# on the device:
qorejs --serve-state device.qml            # listen on 0.0.0.0:4242, no UI

# from your laptop:
qorejs --remote-state device-host:4242 app.qml
```

`device.qml` is an ordinary document whose properties, signals and methods *are*
the device API. `app.qml` is an ordinary Tui document that does `import Device`
and never mentions a socket. **The import is the seam.** The same `app.qml` runs
against a local `Device` module unchanged; local vs remote is a deployment
choice.

Both modes need the optional **`Qore.HttpServer`** plugin (built by default;
`QOREJS_BUILD_HTTPSERVER=OFF` removes it, and the mode then fails at startup).

## How it works

1. `--serve-state` loads `device.qml` headless and introspects it with
   `repl.interfaceOf()` — the whole `QMetaObject` as an `InterfaceDesc`
   (`{typeName, properties, signals, methods, enums}`). It filters that down to
   what it can actually stream (wire-serializable scalars; a `var` property
   holding an object is dropped), and that projection becomes both the wire
   contract **and the ACL**: only listed methods are callable, only writable
   listed properties accept a write.
2. A client connects to `ws://host:port/device`. The device sends the filtered
   descriptor as the first frame, then a full property dump.
3. `--remote-state` **generates** the `Device` QML module from that descriptor —
   synthesized QML source per exposed type, plus a hand-written relay singleton
   `Device.Remote` — writes it to a temp dir, and puts it on the engine's import
   path with `addImportPath()`.
4. It hands the live socket to `Remote.adopt()` — reusing the connection it
   already made rather than opening a second one — then loads `app.qml`. From here
   property changes stream in over `NOTIFY`, signals arrive as `onXyz`, methods
   return Promises, and writes go back out.

Proxies are *synthesized QML*, not dynamic metaobjects: `QMetaObjectBuilder` is
private Qt API, while QML-declared members do land in the runtime metaobject.
`QOREJS_PROXY_DUMP=<dir>` writes the generated sources somewhere readable.

## Why a host process, not just `qorejs app.qml`

`import Device` resolves when the app document is **compiled**, so the proxy
types must exist before it loads. That is exactly what `--remote-state` does
before touching `app.qml` — and it has one consequence worth knowing:

> **No connection means no types, hence no UI.** An unreachable device exits
> non-zero instead of rendering.

Once connected, a dropped link does *not* end the process: proxy properties
**freeze at their last value**, `Device.Remote.connected` flips false and
`disconnected()` fires, so a document can opt into a banner or a retry.
`Device.Remote.reconnect()` dials the same endpoint again; if the device came
back with the *same* interface the session resumes, and if its interface changed
the version guard below trips instead.

## Bind, don't read at startup

The connect-time dump lands **after** the app document loads — the proxies
register with the relay during that load, while the frame is still in flight. So
an imperative read in `Component.onCompleted` sees the proxy's zero value
(`""`, `0`, `false`), not the device's:

```qml
Component.onCompleted: console.log(sys.model)   // "" — too early
Label { text: sys.model }                       // fills in a moment later
```

Bindings need no care here, which is the normal case; only imperative startup
code does. Wait for a value (or for `Device.Remote.connected` plus the first
change) if you must read one eagerly.

## Wire protocol (JSON text frames, one message = one frame)

```
down (device -> client):
  {"t":"iface","id":0,"name":"SystemInfo","hash":"…","iface":{…}}  first frame
  {"t":"dump","id":0,"props":{...}}          full snapshot on connect
  {"t":"prop","id":0,"name":"...","value":…} a streamed property change
  {"t":"sig","id":0,"name":"...","args":[…]} a relayed signal
  {"t":"ret","rid":N,"value":…,"error":""}   a method return
  {"t":"error","msg":"..."}                  e.g. a second client refused
  {"t":"log","rec":{"level":"wrn","category":"device","file":"…","line":N,
                    "time":1753500000000,"msg":"…"}}   a device log record
  {"t":"src","entry":"app.qml","files":{"app.qml":"…","Panel.qml":"…"}}
up (client -> device):
  {"t":"call","rid":N,"id":0,"method":"...","args":[…]}
  {"t":"set","id":0,"name":"...","value":…}
  {"t":"logfilter","default":"wrn","filters":{"net":"inf","sys.*":"err"}}
  {"t":"srcget"}                             ask the device for its app document
```

`name` is the proxy type name — a QML document's own metaobject is called
`QObject_QML_<n>`, so the device names its exported type via `objectName` (file
stem as fallback).

**Version guard.** `hash` is a SHA-256 of the descriptor. A client that
reconnects to a device whose interface changed under it logs, rejects pending
calls, fires `Device.Remote.interfaceChanged()`, closes and freezes — its proxy
types are already compiled into the engine and cannot be regenerated in place.

**Two-way writes** use *provenance suppression*: the device skips echoing a
change back to the peer whose write caused it. With several peers connected the
suppression is per-peer — everyone else still gets the update, so a write by one
client is visible to the others.

**Multiple clients** are served concurrently (§10.5). They share one device
object: one set of NOTIFY connections, fanned out. Consequences worth knowing:
a method call mutates state every peer sees, the log subscription (`logfilter`)
is per-peer, and a peer whose socket dies is retired on the first failed send —
`closed` is not always emitted. Who may connect is answered by
`QOREJS_REMOTE_TOKEN` (below) when it is set, and by what the device is
listening on when it is not.

## The log channel

The device's log records ride the **same** WebSocket as its state, as `log`
frames — no second port to open on the target. On the client they are handed to
`Log.inject()`, so they land in `Log.history()`, a `LogView` and every local
backend exactly as if they had been logged locally, under a **`dev.` category
prefix**: a device's `net` category reads as `dev.net`, and `dev.*` addresses
the whole remote half in one filter key.

```bash
qorejs --remote-state pi.local app.qml                     # everything the device logs
QOREJS_REMOTE_LOG=wrn qorejs --remote-state pi.local app.qml   # warnings and worse
QOREJS_REMOTE_LOG=off qorejs --remote-state pi.local app.qml   # channel muted
```

`QOREJS_REMOTE_LOG` sends a `logfilter` frame, so the filtering happens **at the
device** — a muted channel costs no bandwidth. Levels are the usual
`dbg`/`inf`/`wrn`/`err` plus `off`; the frame also carries per-category
`filters` (the control shape `Qore.LogNet`'s listen mode uses), which a custom
host can send at any time to re-narrow a live subscription. Inbound log traffic
is only ever this: a client narrows what it receives, it never injects a record
into the device.

Two things the device does NOT ship: its own host narration (the `▶`/`◀` frame
echoes — otherwise logging a frame would log a frame), and anything its own
logging gate already dropped. A device's `console.log` is filed under its
document stem (`device.qml` → `device` → `dev.device` on the client), an
explicit `Log.get("net")` under its own name.

If the client app is a fullscreen `Tui` `Screen`, call `Log.muteChain(true)` as
usual — injected records reach stderr like any other, and stderr corrupts an
alt-screen.

## Addresses and knobs

```bash
qorejs --serve-state device.qml                  # 0.0.0.0:4242 (default)
qorejs --serve-state device.qml 127.0.0.1:9000   # explicit bind + port
qorejs --serve-state device.qml 0.0.0.0:0        # ephemeral port (printed)
qorejs --remote-state host:4242 app.qml
qorejs --remote-state host app.qml               # port defaults to 4242
qorejs --remote-state host:4242                  # no document: run the device's own
qorejs --remote-state wss://host:4242 app.qml    # TLS
```

## Source serving

A client normally has `app.qml` on disk. With **no** document argument it asks
the device for one (`{"t":"srcget"}`) and runs what comes back — the files land
in the same temporary directory as the generated `Device` module, so relative
imports resolve. The device answers only when it was started with
`QOREJS_SERVE_SOURCE`; otherwise it refuses and the client exits with the reason.

```bash
QOREJS_SERVE_SOURCE=/opt/ui qorejs --serve-state device.qml   # a dir of .qml/.js
QOREJS_SERVE_SOURCE=/opt/ui/app.qml qorejs --serve-state device.qml
qorejs --remote-state pi.local:4242                           # runs /opt/ui/app.qml
```

It rides the state socket rather than an HTTP route on the same server because
that socket is already open, already authenticated and already encrypted.

| Variable | Side | Purpose |
|---|---|---|
| `QOREJS_SERVE_QUIET=1` | device | silence the per-tick property stream in the log (keeps connect/call/set/signal lines) |
| `QOREJS_PROXY_DUMP=<dir>` | client | also write the generated `Device` module there (the relay lands read-only — it is copied out of the binary's resources) |
| `QOREJS_CONNECT_TIMEOUT=<ms>` | client | how long to wait for the device's interface frame (default 10000) |
| `QOREJS_REMOTE_LOG=<level>` | client | minimum level for the device's log channel: `dbg`/`inf`/`wrn`/`err`/`off`. Unset = whatever the device's own gate passes |
| `QOREJS_REMOTE_LOG_PREFIX=<s>` | client | category prefix for injected device records (default `dev.`) |
| `QOREJS_TLS_CERT`, `QOREJS_TLS_KEY` | device | PEM cert + key: the device binds TLS and speaks `wss` (`QOREJS_TLS_KEY_ALGO` default `rsa`, `QOREJS_TLS_PASS` for an encrypted key) |
| `QOREJS_REMOTE_TOKEN=<secret>` | both | shared secret; the device refuses any upgrade without `Authorization: Bearer <secret>` |
| `QOREJS_ALLOW_ORIGIN=<list>` | device | allow-list for browser peers. Set: an unlisted `Origin` is refused, and a missing one is refused unless a token is also in force. Unset: the header is not consulted (a qorejs client sends none) |
| `QOREJS_TLS_INSECURE=1` | client | accept any device certificate (self-signed) |
| `QOREJS_TLS_CA=<pem>` | client | PEM bundle that **replaces** the system trust anchors (pinning); an unreadable file fails the handshake rather than falling back |
| `QOREJS_SERVE_SOURCE=<path>` | device | serve this app document (or directory) to a client that has none |
| `QOREJS_SERVE_SOURCE_ENTRY=<f>` | device | entry document when the above is a directory (default `app.qml`) |

## Security

> **Nothing is encrypted or authenticated until you set the knobs above** —
> the defaults are a plain `ws://` bind with no token.

- A `set` frame **writes device properties** and a `call` frame **invokes device
  methods**. The device's own metaobject is the only ACL — whatever `device.qml`
  declares is what the network can reach. Keep the device document's surface
  deliberate: declare the specific state you mean to publish, never a general
  mechanism (a `function readFile(path)` helper is an arbitrary-file read for
  anyone who connects).
- **A leading `_` keeps a member off the wire** — properties *and* methods. That
  is how a device keeps its internals (a file reader, a poll timer) in plain
  sight without publishing them. The generated proxy also drops `_` names, so a
  call for one can only ever come from a hostile peer; the device refuses it.
- **The log channel is a subscription, not a publishing switch.** A client's
  `logfilter` can only *narrow* what the device ships; it cannot re-enable what
  the device muted. The host mutes its own narration (the `▶`/`◀` frame echoes,
  which carry method names, arguments and paths) and re-asserts that mute after
  every client-supplied rule — per-backend rules are additive and an exact key
  beats a mute, so the order matters.
- Binding `0.0.0.0` exposes the endpoint on every interface. Bind `127.0.0.1`
  and tunnel over SSH when you don't want that.
- **Set `QOREJS_REMOTE_TOKEN`** for anything routable, and send it over `wss://` —
  a bearer token on a plain socket is readable by anyone on the path. A refused
  peer is turned away at the WebSocket upgrade, before it can reach the device's
  metaobject at all.
- **Serving source publishes your UI.** `QOREJS_SERVE_SOURCE` hands the app
  documents to any peer the gate admits; the device warns at startup when it is
  set with no token.
- Several clients are served concurrently and share one device object, so a
  write or a method call by one is visible to all. Per-peer authorization finer
  than "holds the token" does not exist — see
  [`plans/tui-remote.md`](../../plans/tui-remote.md) §10.

## Running the same document locally

`import Device` is the seam, so pointing it at a hand-written module runs the
*same* app with no server:

```bash
QML_IMPORT_PATH=examples/device/local qorejs examples/device/app.qml
```

A local module is substitutable when it matches two shapes the generated proxy
has: methods return **Promises** (remotely a call is a round trip, so callers
write `.then(...)`), and writes go through **`set<Name>()`** rather than a
writable binding — see `examples/device/local/Device/`.

## Reference

- [`examples/device/`](../../examples/device/) — runnable demos: the synthetic
  `device.qml` + `app.qml`, a real `/proc` device + dashboard, a hierarchical
  CLI over the proxy, and the local module above. README has the wire detail.
- `app/qorejs/serve-state-host.js` and `app/qorejs/remote-state-host.js` — the
  two host documents the flags run, embedded as Qt resources.
- `lib/device-proxy.js` (the generator) and `lib/device-remote.qml` (the relay).
