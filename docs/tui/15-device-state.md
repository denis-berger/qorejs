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
4. It hands the live socket to `Remote.adopt()` (the same connection, so a
   single-client device sees one client), then loads `app.qml`. From here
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
up (client -> device):
  {"t":"call","rid":N,"id":0,"method":"...","args":[…]}
  {"t":"set","id":0,"name":"...","value":…}
```

`name` is the proxy type name — a QML document's own metaobject is called
`QObject_QML_<n>`, so the device names its exported type via `objectName` (file
stem as fallback).

**Version guard.** `hash` is a SHA-256 of the descriptor. A client that
reconnects to a device whose interface changed under it logs, rejects pending
calls, fires `Device.Remote.interfaceChanged()`, closes and freezes — its proxy
types are already compiled into the engine and cannot be regenerated in place.

**Two-way writes** use single-client *provenance suppression*: the device skips
echoing the change caused by the client's own write.

## Addresses and knobs

```bash
qorejs --serve-state device.qml                  # 0.0.0.0:4242 (default)
qorejs --serve-state device.qml 127.0.0.1:9000   # explicit bind + port
qorejs --serve-state device.qml 0.0.0.0:0        # ephemeral port (printed)
qorejs --remote-state host:4242 app.qml
qorejs --remote-state host app.qml               # port defaults to 4242
```

| Variable | Side | Purpose |
|---|---|---|
| `QOREJS_SERVE_QUIET=1` | device | silence the per-tick property stream in the log (keeps connect/call/set/signal lines) |
| `QOREJS_PROXY_DUMP=<dir>` | client | also write the generated `Device` module there (the relay lands read-only — it is copied out of the binary's resources) |
| `QOREJS_CONNECT_TIMEOUT=<ms>` | client | how long to wait for the device's interface frame (default 10000) |

## Security

> **`--serve-state` has no authentication and no transport encryption.**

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
- Binding `0.0.0.0` exposes the endpoint on every interface. Bind `127.0.0.1`
  and tunnel over SSH when you don't want that.
- Only one client at a time; a second connection is refused. Multi-client,
  TLS (`Qore.HttpServer` `listenTls`) and auth (the upgrade verifier) are the
  intended next rungs — see [`plans/tui-remote.md`](../../plans/tui-remote.md)
  §10.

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
