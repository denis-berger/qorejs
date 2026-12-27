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
the device API. `app.qml` is an ordinary Tui document that does `import State`
and never mentions a socket. **The import is the seam.** The same `app.qml` runs
against a local `State` module unchanged; local vs remote is a deployment
choice.

`import Device` is the older name of `import State`, and the examples have it: the
same types, the same `Remote`, also in a document that imports both.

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
3. `--remote-state` **generates** the `State` QML module from that descriptor —
   synthesized QML source per exposed type, plus a hand-written relay singleton
   `Remote` — and puts it on the engine's import path. The module exists
   in memory only (`QOREJS_PROXY_DUMP=<dir>` writes a copy to look at).
4. It hands the live socket to `Remote.adopt()` — reusing the connection it
   already made rather than opening a second one — then loads `app.qml`. From here
   property changes stream in over `NOTIFY`, signals arrive as `onXyz`, methods
   return Promises, and writes go back out.

Proxies are *synthesized QML*, not dynamic metaobjects: `QMetaObjectBuilder` is
private Qt API, while QML-declared members do land in the runtime metaobject.
`QOREJS_PROXY_DUMP=<dir>` writes the generated sources somewhere readable.

## Why a host process, not just `qorejs app.qml`

`import State` resolves when the app document is **compiled**, so the proxy
types must exist before it loads. That is exactly what `--remote-state` does
before touching `app.qml` — and it has one consequence worth knowing:

> **No connection means no types, hence no UI.** An unreachable device exits
> non-zero instead of rendering — unless the interface is cached (below).

**Offline start.** With `QOREJS_DEVICE_CACHE=<dir>`, every interface frame the
client receives is saved there, one file per `host:port`. A later start that
names an app document and finds a cached entry loads the app **at once**, from
the cached interface: proxies hold their zero values, `Remote.connected`
is `false`, and the link is dialed in the background. When the device answers,
the connect-time dump fills the proxies and `connected` flips true. An
unreachable device is reported as `disconnected()`, not an exit, so the document
owns retries (`Remote.reconnect()` on a timer). A device whose interface
changed since the cache was written trips the version guard below on its first
frame (`interfaceChanged()`); the cache is refreshed, so the next start builds
the new types. An unreadable cache is ignored with a warning. Starting without
an app document (served source, below) always needs the device.

```sh
QOREJS_DEVICE_CACHE=~/.cache/qorejs/device qorejs --remote-state pi.local:4242 app.qml
```

Once connected, a dropped link does *not* end the process: proxy properties
**freeze at their last value**, `Remote.connected` flips false and
`disconnected()` fires, so a document can opt into a banner or a retry.
A device that loses power or leaves the network closes nothing, so the client asks
one that has been quiet for `Remote.idleInterval` ms (10000; 0 = never) for a
sign of life, and gives the link up when none comes within `answerTimeout` ms
(5000). Browser pages do the same. Not over BLE, where the link itself tells.
`Remote.reconnect()` dials the same endpoint again; if the device came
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
code does. Wait for a value (or for `Remote.connected` plus the first
change) if you must read one eagerly.

## Wire protocol (JSON text frames, one message = one frame)

```
down (device -> client):
  {"t":"welcome","principal":"ops","role":"ops","caps":["src"]}  after hello (authz only)
  {"t":"iface","id":0,"name":"SystemInfo","hash":"…","iface":{…}}  first frame
  {"t":"dump","id":0,"props":{...}}          full snapshot on connect
  {"t":"prop","id":0,"name":"...","value":…} a streamed property change
  {"t":"sig","id":0,"name":"...","args":[…]} a relayed signal
  {"t":"ret","rid":N,"value":…,"error":""}   a method return
  {"t":"error","msg":"..."}                  e.g. no property / read-only
  {"t":"error","code":"unauthorized"}        bad/missing hello token (then close)
  {"t":"error","code":"busy"}                too many unidentified peers (then close)
  {"t":"error","code":"forbidden","name":"…"} write/exec denied on a readable member
  {"t":"error","code":"invalid","name":"…"}  a set value the property cannot take
  {"t":"log","rec":{"level":"wrn","category":"device","file":"…","line":N,
                    "time":1753500000000,"msg":"…"}}   a device log record
  {"t":"src","entry":"app.qml","files":{"app.qml":"…","Panel.qml":"…"}}
  {"t":"pong"}                               the answer to a ping
up (client -> device):
  {"t":"hello","token":"<cred>","proto":1}   identify (authz hosts withhold iface until this)
  {"t":"call","rid":N,"id":0,"method":"...","args":[…]}
  {"t":"set","id":0,"name":"...","value":…}
  {"t":"logfilter","default":"wrn","filters":{"net":"inf","sys.*":"err"}}
  {"t":"srcget"}                             ask the device for its app document
  {"t":"ping"}                               still there? (once identified; an older device ignores it)
```

`name` is the proxy type name — a QML document's own metaobject is called
`QObject_QML_<n>`, so the device names its exported type via `objectName` (file
stem as fallback).

**Version guard.** `hash` is a SHA-256 of the descriptor. A client that
reconnects to a device whose interface changed under it logs, rejects pending
calls, fires `Remote.interfaceChanged()`, closes and freezes — its proxy
types are already compiled into the engine and cannot be regenerated in place.

**Two-way writes** use *provenance suppression*: the device does not echo an
accepted value back to the peer that wrote it, so a client shows its own write at
once (`set<Name>()` updates the proxy, `DeviceClient.set` its `state`). The
writer still gets everything else the write led to: other properties that changed
with it, and a `prop` frame for the written one when the device ended up with a
different value — clamped, rounded to the property's type, or refused. With
several peers connected the suppression is per-peer — everyone else gets the
update, so a write by one client is visible to the others.

A value that has no JSON form (an object with a reference to itself, most
QObjects) cannot be sent: the property or signal is left out with a warning in the
device's log, and a call that returns one is rejected. A call made while the link
is down is rejected with `not connected`. A document may use a device type more
than once; every instance shows the same state. Destroy the ones you create with
`createObject()` when you are done: the relay holds on to each until then.

**A device is not trusted by its client.** The interface it sends becomes QML
source on the client, so a type name that is not a plain QML type name (set it
with `objectName`), an object id that is not a number, or a malformed member list
is refused with "device sent an unusable interface". That does not cover
`--remote-state` *without* an app document: there the client runs the device's own
QML by design.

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
`filters` (the control shape `Log.Net`'s listen mode uses), which a custom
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
qorejs --serve-state device.qml --web-root ./ui    # browser UI from a directory
qorejs --remote-state host:4242 app.qml
qorejs --remote-state host app.qml               # port defaults to 4242
qorejs --remote-state host:4242                  # no document: run the device's own
qorejs --remote-state wss://host:4242 app.qml    # TLS
```

## Browser UI

The same port answers plain HTTP, so a browser is a client too — no qorejs on
the operator's machine (plans/020-wui.md §11.1, "rung 0"). State stays on the
device; the whole UI runs in the browser.

| Path | Serves |
|---|---|
| `/` | the device's web UI — see below for which one |
| `/_auto/` | a page **generated from the interface**: a typed form over the properties (writable ones editable), a button per method, live signal and log tails. Always available — the rescue panel when a custom page breaks |
| `/_qore/device-client.js` | the browser client library both pages use |
| `/_qore/login`, `/_qore/logout`, `/_qore/session` | browser login — see [Browser login](#browser-login) |

`/` comes from the first of these that is present:

1. `--web-root <dir>` on the command line (relative to the working directory);
2. a `_webRoot` property on the device document (relative to the document's
   directory) — `property string _webRoot: "web"`. The leading `_` keeps it
   off the wire, like any internal member;
3. the generated page.

A **named** root that is missing, or has no `index.html`, fails startup — it
never falls back to the generated page, which would hide a typo behind a
working-but-wrong UI. The built-in pages and the library ship inside the
binary; a custom root is served from disk. Nothing served over HTTP carries
device data — that only flows over the WebSocket, behind the upgrade gate.

A custom page loads the library and builds on it:

```html
<script src="/_qore/device-client.js"></script>
<script>
var dev = DeviceClient.connect();               // ws(s)://<this host>/device
dev.watch("cpuTemperature", function (v) { temp.textContent = v; });
dev.on("signal", function (name, args) { /* temperatureAlarm, ... */ });
toggle.onclick = function () { dev.call("toggleLed"); };
led.onchange = function () { dev.set("ledOn", led.checked); };
</script>
```

| Member | Meaning |
|---|---|
| `state`, `iface`, `name`, `status` | current values, the published interface, the device's type name, `connecting`/`open`/`closed`/`unauthorized`/`changed` |
| `on(evt, fn) → off` | `ready(iface, state)` on every (re)connect, `prop(name, value, fromServer)`, `signal(name, args)`, `log(rec)`, `error({code,name,msg})`, `status(s)`, `welcome(w)`, `interfaceChanged(new, old)` |
| `watch(name, fn) → off` | one property: called now if known, then on every change |
| `set(name, value)` | write; throws on a property the interface marks read-only. Optimistic — the device does not echo a peer's own write |
| `call(method, ...args) → Promise` | rejects with the device's error, on an undeclared method, or on disconnect |
| `logFilter(level, filters)` | narrow this page's log subscription at the device; re-sent on reconnect |
| `login(token) → Promise` | trade a credential for the session cookie, then connect; resolves `{principal, role}`, rejects with `err.status` 401 (wrong token) or 404 (the device has no credentials) |
| `logout() → Promise` | clear the cookie and stop (status `unauthorized`); rejects, still logged in, if the device did not confirm it (`err.status`, 0 = unreachable) |
| `session() → Promise` | `{auth: "none" \| "session" \| "required", principal?, role?}` |
| `principal`, `role` | who the device admitted this page as (authz hosts) |

It reconnects on its own (jittered backoff). Reconnecting onto the **same**
interface resumes — the dump refreshes `state` and `ready` fires again; a
**changed** interface stops it with status `changed` (the generated page
reloads itself), and so does an identity refusal (`unauthorized`).

**Origin.** Every host — this one and `--serve` — refuses a WebSocket upgrade
from a *foreign* page: otherwise any website the operator visits could drive a
device on their LAN (cross-site WebSocket hijacking). The device's own page is
accepted when it is addressed by **IP literal, `localhost` or the device's own
mDNS name** (`<hostname>.local`, e.g. `http://cm4.local:4242` on a host named
`cm4`), or by the `.local` name Avahi answers for the device when that
differs (a conflict rename, `cm4-2.local`, when two devices share a host
name). Any other name (`cm4.lan`) must be listed in
`QOREJS_ALLOW_ORIGIN`, because DNS rebinding can forge a
matching `Host` for a name an attacker resolves — never for an IP address, and
never for a `.local` name, which resolves only by multicast on the LAN. A peer
that sends no `Origin` (every qorejs client) is unaffected.

### Browser login

A browser can neither send the `Authorization` header `QOREJS_REMOTE_TOKEN`
checks (the WebSocket API has no way to set one) nor keep a token where page
script cannot read it. So on a device with **any** credential configured —
`QOREJS_REMOTE_TOKEN`, `QOREJS_REMOTE_TOKENS` or `QOREJS_REMOTE_ACL` — a
browser logs in once with one of those same tokens and gets a session cookie;
the WebSocket upgrade is then authenticated by the cookie. Nothing new to
configure: the credentials ARE the deployment's existing ones.

| Route | |
|---|---|
| `POST /_qore/login` | body `{"token":"…"}` (or `token=…` form-encoded). `200 {principal, role}` + `Set-Cookie`; `401` wrong token; `404` no credentials configured; `403` foreign `Origin` |
| `POST /_qore/logout` | expires the cookie |
| `GET /_qore/session` | `{"auth":"none"}` (open device), `{"auth":"session", principal, role}`, or `401 {"auth":"required"}` |

The generated page shows a login form when the device asks for one and a
"Log out" button once logged in; a custom page calls `dev.login(token)`.

- **The cookie** is `qore_session_<port>` — `HttpOnly`, `SameSite=Strict`,
  `Path=/`, `Secure` under TLS. The port is in the name because browsers scope
  cookies by host, not port: two devices behind one address would otherwise
  overwrite each other's session. Its value is the principal, an expiry and an
  HMAC-SHA256 over both **and the principal's current token** — rotating a token
  invalidates every session issued against it.
- **The upgrade** accepts the cookie only beside an acceptable `Origin` (the
  device's own page, or `QOREJS_ALLOW_ORIGIN`). On a per-principal host the
  principal is taken from the cookie at connect — no `hello`, so the token never
  reaches page JavaScript after the login call. A browser without a valid
  session is refused at the upgrade (HTTP 401), before any socket exists —
  with one exception: a browser from an origin **listed** in
  `QOREJS_ALLOW_ORIGIN` (not the device's own page) may connect without a
  session and must then identify by `hello` within 5 s, like a qorejs client.
  That is the wasm client's path (`wui-wasm.html` asks for a token once and
  keeps it per device). A token never rides a request automatically, so
  this opens no cross-site hijacking route; it applies to the state seam
  only (`--serve-web` has no `hello`) and needs per-principal tokens — a
  legacy `QOREJS_REMOTE_TOKEN` still wants a `Bearer` header a browser can't
  send.
- **Refused vs. down.** A browser's WebSocket reports a refused upgrade exactly
  like an unreachable device (close 1006). After a connect that fails before any
  frame, the client asks `/_qore/session`: a `401` stops it with status
  `unauthorized` (the page offers its login form); anything else retries.
- **Lifetime.** `QOREJS_WEB_SESSION_TTL` seconds (default 12 h). The HMAC key is
  random per process unless `QOREJS_WEB_SECRET` is set — so by default a device
  restart logs every browser out. A session is checked when a socket opens; an
  open socket outlives the cookie's expiry (and a logout in another tab) until
  its next reconnect.
- **Use TLS.** Over plain `http` the token (at login) and the cookie (on every
  request) cross the network in the clear; the host warns at startup. Failed
  logins cost the guesser 300 ms each and are logged — that slows serial
  guessing, it is not rate limiting.

A `--remote-state` qorejs client is unaffected: it sends no `Origin`, presents
the bearer header and/or `hello` exactly as before.

### Serving the WebAssembly home

The wasm build's page payload lands in `build-wasm/web/` (`index.html`,
`wui-wasm.html`, `qorejs.js/.wasm`, …). Serve it as the device's web root and
the browser runs the app engine itself, against the device that served it:

```bash
QOREJS_TLS_CERT=cert.pem QOREJS_TLS_KEY=key.pem \
    qorejs --serve-state device.qml 0.0.0.0:4242 --web-root build-wasm/web
# phone: https://<device-ip>:4242/   (accept the self-signed cert once)
```

`index.html` opens `wui-wasm.html?app=remote`. With no `?ws=` the page talks to
its own origin: `wss://` from an `https` page, `ws://` from `http`. Being the
device's own page, it logs in at `/_qore/login` on an authz device and holds
the session cookie, not the token. Reached by its own `<hostname>.local` it is
still the own page; by any other name it is a foreign origin to the gate (DNS
rebinding — see `sameOriginLiteral`): list that name in
`QOREJS_ALLOW_ORIGIN`. The device checks the cookie only when a connection
opens, so a session that expires (`QOREJS_WEB_SESSION_TTL`) while the link is
up is noticed on the next connect: whenever the link drops, the page asks
`/_qore/session` until the device answers, and shows the login form again if
the session is gone.

**Offline page load.** The page installs a service worker (`sw.js`) that
keeps a copy of the page payload, so it still opens while the device is down
and renders the app from the cached interface (`link: connecting…`). Online
it always fetches from the device first, so page, engine and device never
drift apart. Browsers install a service worker only from a **trusted** https
origin: with a self-signed cert the user clicked through, registration is
refused and the page simply can't load while the device is down. Use a cert
the phone trusts (a private CA installed on the phones, or a public cert) to
get offline page load (see below). The worker is registered once the page has loaded, and
fills its cache by revalidating against the browser's HTTP cache, so the
payload is still downloaded only once.

**A private CA (`qorejs-ca`).** Installed next to `qorejs`; run it on a
workstation (it drives the `openssl` CLI). Create the CA once, issue one cert
per device, trust the CA once per phone:

```bash
qorejs-ca init                         # ~/.config/qorejs/ca (or $QOREJS_CA_DIR)
qorejs-ca issue cm4 192.168.1.20       # names cm4, cm4.local and the address
# copy issued/cm4/{cert,key}.pem to the device:
QOREJS_TLS_CERT=cert.pem QOREJS_TLS_KEY=key.pem qorejs --serve-state ...
```

Phones: install `ca.pem` as a CA certificate (Android: Settings › Security ›
Encryption & credentials › Install a certificate › CA certificate; iOS: open
it as a profile, install it, then enable it under General › About ›
Certificate Trust Settings). Native clients trust it with
`QOREJS_TLS_CA=ca.pem`. The page then loads without a warning, the service
worker installs, and `wss://<address>` works for every name and address the
cert lists. Device certs last 825 days (`--days`), the longest iOS accepts.
Keep `ca-key.pem` private: it can issue a cert for any device.

**Payload size.** The build writes `build-wasm/web/qorejs.wasm` optimized for
size and without debug info (~8.4 MB; the build tree keeps the ~35 MB debug
build), plus gzip siblings of the larger files that the device sends
compressed: about 2.7 MB of wasm on the wire. To save flash, ship only the
`.gz` copies of `qorejs.wasm` and `qorejs.js`: every browser accepts gzip.
`-DQOREJS_WASM_WEB_OPTIMIZE=OFF` keeps the debug build in `web/` too.

**License.** `qorejs.wasm` contains Qt, which for WebAssembly is available under a commercial
license or GPLv3, not LGPL ([Qt documentation](https://doc.qt.io/qt-6/wasm.html)). A device
that hands the file to browsers distributes it, so without a commercial license the terms of
GPLv3 apply to it.

## Discovery

A device bound to a wildcard address (`0.0.0.0:4242`) announces itself on the
LAN through Avahi (mDNS/DNS-SD), so a phone or a client finds it by name
without knowing its IP:

```
$ avahi-browse -rt _qorejs._tcp
=  eth0 IPv4 cm4 (state)    _qorejs._tcp  local
   hostname = [cm4.local]   port = [4242]   txt = ["scheme=wss" "mode=state"]
```

The service type is `_qorejs._tcp` for all three hosts; TXT `mode=` says
which (`state` for `--serve-state`, `web` for `--serve-web`, `screen` for
`--serve`) and `scheme=` how to connect (`ws`, `wss`, `tcp`; `wss` means the
page is https). The instance name defaults to `<hostname> (<mode>)`
(`QOREJS_MDNS_NAME` sets it); Avahi renames it on a collision (`cm4 (state)
#2`). The page is then at `https://cm4.local:4242/`, which counts as the
device's own page (see [Browser UI](#browser-ui)).

It needs the `Qore.DBus` plugin and `avahi-daemon` on the system bus
(Buildroot: `BR2_PACKAGE_AVAHI` + `BR2_PACKAGE_AVAHI_DAEMON` + D-Bus). Without
them the host logs one line and runs unannounced. `QOREJS_MDNS=0` turns it
off; `QOREJS_MDNS=1` announces even a host bound to a specific address — on
that address's interface and family only (finding the interface needs the
`Qore.Network` plugin; without it, every interface). The entry disappears
when the host exits. Avahi starting after the host (boot order), restarting,
or changing the host name is followed: the entry is registered (again) once
Avahi is running.

**Finding a host.** `qorejs --discover [seconds]` browses for two seconds by
default and lists what answered:

```
$ qorejs --discover
NAME         MODE    ADDRESS                  HOST
cm4 (state)  state   wss://192.168.0.5:4242   cm4.local
```

The client modes take `mdns:<name>` as their address. The name is the
instance name, or the bare host name for the default one: `mdns:cm4` finds
`cm4 (state)` for `--remote-state` and `cm4 (screen)` for `--remote-ui`.

```bash
qorejs --remote-state mdns:cm4 app.qml
qorejs --remote-ui "mdns:cm4 (screen)"
```

It resolves to the host's IPv4 address when it has one (IPv6 otherwise), so
the client needs no `.local` name resolution of its own, and uses the scheme
the host announced. Any machine on the link can announce any name, so the
announcement cannot lower the transport: with `QOREJS_TLS_CA` or
`QOREJS_TLS_INSECURE` set, a host that announces `ws` or `tcp` is refused before
anything is sent. Without either, a token goes out over an announced `ws` with a
warning. A wss host is reached by address: its certificate must
name that address, or set `QOREJS_TLS_CA` / `QOREJS_TLS_INSECURE` as usual.
A host of the other mode is refused with a message; a name nobody announced
fails after Avahi's 5 s timeout. Both need the `Qore.DBus` plugin and Avahi on
the client too (`--discover` needs Avahi 0.8).

A browser cannot browse mDNS: a phone's browser reaches the device by typing
`cm4.local` (Android and iOS resolve `.local`).

## Bluetooth LE link

`--ble[=hciN]` serves the same seam over a BLE GATT link as well, so a phone
reaches the device with no network between them:

```bash
QOREJS_REMOTE_TOKENS=phone:s3cret qorejs --serve-state device.qml --ble
# ble: serving the seam on hci0 as 'qorejs'
```

The host registers one GATT service with BlueZ (over D-Bus — needs the
`Qore.Bluetooth` and `Qore.DBus` plugins and `bluetoothd`, no root) and a
connectable legacy advertisement carrying its UUID, named by
`QOREJS_BLE_NAME` (8 characters at most; default `qorejs`). A linked central
is one more peer: same frames, same ACL, same log channel, same `hello`.

- **Credentials are required.** A BLE peer has no upgrade gate, only its
  `hello`, so `--ble` refuses to start without `QOREJS_REMOTE_TOKENS` or
  `QOREJS_REMOTE_ACL`. The legacy `QOREJS_REMOTE_TOKEN` on its own doesn't
  count, because it leaves `hello` unchecked. An unbonded link carries the
  token in the clear (the host warns, like it does for plain http).
- **One central at a time.** BlueZ sends every notification to every
  subscribed central, so a second central that touches the seam while one
  is linked is refused and disconnected.
- **The client is the WebAssembly page**: `wui-wasm.html?app=remote&ws=ble:`
  in Chrome. A tap opens the browser's device chooser (filtered on the
  service), and a reconnect reuses the chosen device without asking again.
  Web Bluetooth exists only in Chrome (not in Safari, and not in Android's
  WebView) and only on an https:// or localhost page. A page the device
  serves over plain http has no Bluetooth. For development on Android,
  `chrome://flags/#unsafely-treat-insecure-origin-as-secure` lifts that.
- **PHY**: Web Bluetooth has no control of it and a link starts on 1M, so the
  device asks for another one. `--ble-phy=<phy>` does that after each connect:
  `1m`, `2m`, `coded`, `coded/s2`, `coded/s8` or a preference such as `2m,1m`.
  It needs `CAP_NET_RAW` ([`LePhy`](../qorejs/06-qore-namespace.md#phy-of-a-link-lephy)).
  The page sees the PHY in `Remote.link.phy` and may ask for one itself, with
  `Remote.requestPhy("coded/s8")`. `--ble-phy-allow=<list>` says for which:
  `1m,2m,coded` by default, and an empty list refuses all.
  `scripts/ble-phy-probe.sh` (root) asks a live link to switch to Coded and
  reports what it ends up on.

Wire format (`lib/ble-frames.js`, shared by the device and the page):
- **RX** (read + write + write-without-response) carries the central's
  writes.
- **TX** (notify) carries the device's notifications.
- **Chunks**: each frame is split into chunks with a 1-byte header (bit 7
  FIN, bits 0–6 a sequence number per direction) followed by payload. A
  sequence gap closes the link.
- **Handshake**: the central subscribes to TX, then reads RX. The device
  answers `{"v":1,"mtu":N}`, since the browser never learns the MTU. The
  device refuses that read before the subscription. Design notes:
  `plans/027-wui-local-home.md` §8.3.

## Source serving

A client normally has `app.qml` on disk. With **no** document argument it asks
the device for one (`{"t":"srcget"}`) and runs what comes back — the files stay
in memory, in one directory, so relative imports between them resolve. The device answers only when it was started with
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
| `QOREJS_PROXY_DUMP=<dir>` | client | also write the generated `State` module there |
| `QOREJS_CONNECT_TIMEOUT=<ms>` | client | how long to wait for the device's interface frame (default 10000) |
| `QOREJS_DEVICE_CACHE=<dir>` | client | cache each device's interface there; a later start with an app document and a cached entry runs offline until the device answers (see "Offline start") |
| `QOREJS_REMOTE_LOG=<level>` | client | minimum level for the device's log channel: `dbg`/`inf`/`wrn`/`err`/`off`. Unset = whatever the device's own gate passes |
| `QOREJS_REMOTE_LOG_PREFIX=<s>` | client | category prefix for injected device records (default `dev.`) |
| `QOREJS_TLS_CERT`, `QOREJS_TLS_KEY` | device | PEM cert + key: the device binds TLS and speaks `wss`; only one of the two set refuses to start (`QOREJS_TLS_KEY_ALGO` default `rsa`, `QOREJS_TLS_PASS` for an encrypted key) |
| `QOREJS_REMOTE_TOKEN=<secret>` | both | shared secret; the device refuses any upgrade without `Authorization: Bearer <secret>`. Also the credential a `--remote-state` client presents in-band. Set *beside* multi-principal config it is the `@` full-surface principal; set *alone* it leaves the identity layer off (every admitted peer sees everything) |
| `QOREJS_REMOTE_TOKENS=<list>` | device | per-peer authz, env form: `principal:credential` comma list (e.g. `admin:s3cr3t,ops:0psT0ken,ro:public`). Activates `hello`/projection; principal == role |
| `QOREJS_REMOTE_ACL=<file.json>` | device | per-peer authz, JSON form (supersedes the env list); carries per-principal log grants and the `src` capability the env form cannot express |
| `QOREJS_REMOTE_PRINCIPAL_TOKEN=<c>` | client | this peer's identity for the in-band `hello`, when the admission secret above is shared across peers. Defaults to `QOREJS_REMOTE_TOKEN` |
| `QOREJS_MAX_PENDING=<n>` | device | most peers that may hold a socket without having sent `hello` (default 8; `0` disables the cap) |
| `QOREJS_MAX_MESSAGE=<MiB>` | device | largest message a peer may send (default 4; `0` disables the limit). A larger one ends the connection with code 1009 |
| `QOREJS_MAX_BACKLOG=<MiB>` | device | most unread data kept for one peer (default 8; `0` disables the limit). A peer over it is dropped at the next frame; it may reconnect and gets a fresh dump |
| `QOREJS_ALLOW_ORIGIN=<list>` | device | allow-list for browser peers, on top of the always-on foreign-origin refusal (see [Browser UI](#browser-ui)). Set: an `Origin` that is neither listed nor the device's own page (IP literal, `localhost`, `<hostname>.local`) is refused, and a missing one is refused unless a token is also in force. A qorejs client sends no `Origin` |
| `QOREJS_PUBLIC_URL=<url>`, `QOREJS_TRUSTED_PROXY=<list>` | device | behind Apache or nginx: the address browsers use, and whose `X-Forwarded-For` to believe (see [Behind Apache or nginx](../wui/deploy.md)). The origin of the URL counts as listed on `QOREJS_ALLOW_ORIGIN` |
| `QOREJS_MDNS=0\|1`, `QOREJS_MDNS_NAME` | device | announce on the LAN as `_qorejs._tcp` (see [Discovery](#discovery)). Unset: only when bound to a wildcard address; `0` never; `1` always |
| `QOREJS_QR=0\|inverse` | device | the page address as a QR code on the console at start (default on; `inverse` for a dark terminal) |
| `QOREJS_WEB_SECRET=<s>` | device | HMAC key for browser session cookies, so sessions survive a restart (default: random per process) |
| `QOREJS_WEB_SESSION_TTL=<s>` | device | browser session lifetime in seconds (default 43200 = 12 h) |
| `QOREJS_BLE_NAME=<s>` | device | name in the Bluetooth advertisement, 8 characters at most (default `qorejs`) |
| `QOREJS_BLE_PHY=<phy>`, `QOREJS_BLE_PHY_ALLOW=<list>` | device | the same as `--ble-phy` and `--ble-phy-allow` (see [Bluetooth LE link](#bluetooth-le-link)) |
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
  write or a method call by one is visible to all. **Per-peer authorization**
  (different peers see different members) is available — see
  [Per-peer authorization](#per-peer-authorization) below. Without it, every
  admitted peer gets the full published surface.

## Per-peer authorization

The upgrade gate (`QOREJS_REMOTE_TOKEN` / `QOREJS_ALLOW_ORIGIN`) answers *who may
connect*; every admitted peer then gets the same published surface. Per-peer
authorization answers *who may touch what* — a device publishing `readTemp()`
and `reboot()` can admit a monitoring peer without handing it the reboot button.

It is off by default: with neither `QOREJS_REMOTE_TOKENS` nor `QOREJS_REMOTE_ACL`
set, the device sends its interface immediately and every peer sees everything
(today's behavior — the existing tests are unchanged). Set either knob and the
device **withholds its interface until the peer identifies itself**:

```
client -> {"t":"hello","token":"<credential>","proto":1}
host   -> {"t":"welcome","principal":"ops","role":"ops","caps":["src"]}   then iface, dump ...
     or -> {"t":"error","code":"unauthorized"}                            then close
```

A socket that does not `hello` within ~5 s is dropped, and at most
`QOREJS_MAX_PENDING` (default 8) sockets may be waiting at once.

**Keep the upgrade gate.** The two layers are independent: `QOREJS_REMOTE_TOKENS`
alone installs *no* upgrade gate, so anyone who can reach the port may open a
socket and attempt a `hello` (the device warns at startup when so configured).
The intended production shape is both — `QOREJS_REMOTE_TOKEN` (or
`QOREJS_ALLOW_ORIGIN`) to admit, the principal table to entitle. The client then
carries two credentials, because the device has two gates: the admission secret
is shared by every peer and so cannot also name one.

```sh
# device: admit with the gate secret, entitle from the table
QOREJS_REMOTE_TOKEN=gate-secret \
QOREJS_REMOTE_ACL=/etc/qorejs/device-acl.json \
    qorejs --serve-state device.qml 0.0.0.0:4242

# client: gate secret in the upgrade header, identity in the hello
QOREJS_REMOTE_TOKEN=gate-secret \
QOREJS_REMOTE_PRINCIPAL_TOKEN=0psT0ken \
    qorejs --remote-state device:4242 app.qml
```

Omit `QOREJS_REMOTE_PRINCIPAL_TOKEN` and the gate secret is presented as the
identity too — which on a host that also sets the table resolves to `@`, the
full-surface principal (the legacy single-token deployment, unchanged).

**Two halves, split by what changes independently:**

- *Deployment supplies the role* (`principal → role`). Env form
  `QOREJS_REMOTE_TOKENS='admin:s3cr3t,ops:0psT0ken,ro:public'` (principal ==
  role, flat); JSON form `QOREJS_REMOTE_ACL` supersedes it and also carries
  per-principal log grants and the `src` capability:
  ```json
  { "admin": {"token":"s3cr3t","log":["*"],"src":true},
    "ops":   {"token":"0psT0ken","log":["net","ops.*"]},
    "ro":    {"token":"public"} }
  ```
  The legacy `QOREJS_REMOTE_TOKEN`, when set beside either knob, is admitted as
  the `@` principal: full surface, `src`, unrestricted log grant, `_acl` bypassed
  — so the peer holding the gate secret keeps working. Name that same token in
  the table to give it a role instead (an explicit entry wins).
- *The document supplies the rule* (`member → required role`), beside the members
  it names, as a `_acl` property (already `_`-prefixed ⇒ off the wire):
  ```qml
  property var _acl: ({
      "*":        ["ro","admin"],                       // default for unnamed members
      "reboot":   "admin",                              // method: admin only
      "ledOn":    { read: ["ro","admin"], write: "ops" },
      "secret":   { read: "admin" },                    // property: hidden from non-admins
      "alarm":    { signal: "ops" }                     // signal: ro never receives it
  })
  ```
  A rule value is a role string, an **array** of roles, or a per-verb object
  `{read, write, signal, call}`. A bare string/array grants the verbs the member
  *kind* implies — and for a property that is **read *and* write**: `"tempC":
  "ro"` lets `ro` write it. Use the object form (`{read: "ro"}`) for read-only.
  An enum type counts as a readable member, so the `"*"` default governs enums
  too. Roles are **flat** — `admin` is not implicitly `ops`; list both if both
  apply. An optional `_authorize(role, verb, name) -> bool` document function is
  consulted *after* the rule and may only narrow it. It is asked about **every**
  member the rule lets through, also one no rule names, so it can be the whole
  policy on its own; anything but a true answer denies, and so does a throw
  (logged once). `verb` is `r`, `w`, `x` (call) or `s` (signal). It is called on
  every enforcement point, so it should be a cheap function of its arguments (a
  document that defines one disables the per-role projection cache).

**Four enforcement points** (a control only if all four hold):

1. **Interface projection** — each peer's `iface` is built from its role, so the
   client's generated proxy can only touch what the peer may touch (correct by
   construction). The version-guard `hash` is computed over the *projected*
   descriptor, so a role change shows up as `interfaceChanged()`.
2. **Fan-out** — property NOTIFY and signal broadcasts skip any peer whose role
   may not read/receive that member (alongside the existing provenance
   suppression).
3. **Inbound `set` / `call`** — re-checked on every frame. A read-denied member
   is *hidden* (`no property` / `no method` — no existence disclosure); a
   write/exec denied on a member the peer *can* read is explicitly
   `{"t":"error","code":"forbidden","name":"…"}`. Every deny is logged host-side.
4. **Log subscription** — a peer's `logfilter` is clamped to its category grant,
   so it cannot widen what its role was allowed.

**Source serving** (`srcget`) is its own capability, granted per role (`"src":
true` in the ACL), default off for anything but the full-surface principal.
`QOREJS_SERVE_SOURCE` remains the master switch; a peer without the capability is
refused before it is looked at.

Caveat worth knowing: `_acl` is inert unless the *host* is authz-configured. A
device with an `_acl` started under a single `QOREJS_REMOTE_TOKEN` (or no token)
publishes its full surface — the deployment supplies the roles, and without
principals there are no roles to check. The SCREEN seam (`--serve` /
`--remote-ui`) has no metaobject to gate and is not covered here; see
[`plans/021-remote-authz.md`](../../plans/021-remote-authz.md) §6.

## Running the same document locally

`import State` is the seam, so pointing it at a hand-written module runs the
*same* app with no server:

```bash
QML_IMPORT_PATH=examples/device/local qorejs examples/device/app.qml
```

The module has the name the document imports, `Device` in this example.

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
