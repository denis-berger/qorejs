# WUI local home — the engine on the phone

Status: §7 DECIDED (2026-10-06) — one source, three hosts; nothing landed
yet. Continues `plans/wui.md` §3 (option A) and §4.1 (the home axis / "the
mix").

## 1. Idea

Run the `import Wui` document on the phone (or any client), not on the
device. Device data stays on the device behind the existing **state seam**
(`--serve-state` + `import Device`, `plans/tui-remote.md` §6). The UI is homed
where the interaction is; the data is homed where the hardware is. That is
wui.md §4.1's "mix", with the cut placed at the `Device` import.

`--remote-state host:port app.qml` already does exactly this with Tui as the
renderer. This plan swaps in a WUI renderer and a phone as the host.

## 2. One document, three homes

Author an app as a pair:

- `device.qml` — state: `Process`, `Sql`, sensors, Bluetooth, files.
- `app.qml` — `import Wui` UI; touches the device ONLY via `import Device`.

Rule: **the import is the seam** — app code never reaches device hardware
directly. Then the same pair deploys as:

| Home | UI engine | Device link |
|---|---|---|
| device-hosted web | CM4, `--serve-web app.qml --device device.qml` | in-process `Device` — LANDED 2026-10-07: generated proxies over a local bridge relay (`lib/device-local.qml`) |
| phone-local | phone (§3) | `--serve-state device.qml` over wss, or BLE (§5) |
| desktop | browser (WASM) or native build | same as phone |

## 3. Two hosts for the engine

### 3.A qorejs on WASM, in the webview

- **Renderer = the existing patcher, no element rewrite.** `wui-sync` emits
  frames over a WebSocket today; in WASM sync and patcher share one page, so
  replace the socket with an in-page bridge (emscripten call both ways).
  Frame protocol, events, hooks, `Element.scripts` unchanged.
- **State-seam client.** `QWebSocket` on WASM rides the browser WebSocket.
  Blocker: our `WebSocket` client lives in `qore:httpserver`, which links
  `Qt6::HttpServer` (absent on WASM) — split the client into its own plugin.
- **Static plugins** (no dlopen on WASM): a static `qorejs_register_module`
  table + `Q_IMPORT_PLUGIN`. Same work as iOS in 3.B.
- `QCoreApplication::exec()` cannot block — asyncify or a non-blocking
  start path. Threads only with COOP/COEP headers.
- `device-proxy.js` `writeModule` writes to MEMFS — fine.
- Payload: multi-MB, slow cold start, V4 interpreter only.
- Distribution: PWA, Capacitor for the stores, desktop browsers — one
  artifact everywhere.

### 3.B Native Qt app embedding `qore-runtime`

- Loopback `--serve-web` host inside the app + a WebView pointed at it.
  Near-zero new protocol.
- Native V4 speed; full plugin set incl. `Qore.Sql` (offline store) and
  `Qore.Bluetooth` (QtBluetooth supports Android + iOS).
- Costs: per-platform Qt port; iOS forbids dlopen (static plugins, as 3.A)
  and has no `QProcess`; QtWebView pulls QtQuick (acceptable in a phone app
  shell — the embedded binary rule doesn't apply); loopback server suspended
  in background on iOS (fine for a foreground UI).

## 4. Offline-tolerant `import Device` (needed by both)

`remote-state-host.js` today: no connection ⇒ no types ⇒ no UI. A phone app
must start without the device. Options:

1. cache the last InterfaceDesc (or generated module) and load it at
   startup, `Remote.connected === false` until the link comes up;
2. ship the generated `Device` module in the app, pinned to a device API
   version; check compatibility on connect.

Freeze-on-disconnect (tui-remote §10.8) already covers after first connect.

Status (2026-10-07): the device-HOSTED half landed — `--serve-web --device`
generates the same proxies from the device document's interface (same wire
projection as `--serve-state`) and binds them through `lib/device-local.qml`
(state via `Qt.binding`, methods → resolved Promises, signals forwarded).
Remaining for a phone home: options 1/2 above (start without the device).

Status (2026-10-09): **option 1 LANDED** for `--remote-state` —
`QOREJS_DEVICE_CACHE=<dir>`: every `iface` frame is cached per endpoint
(write-then-rename); a start with an app document and a cached entry generates
the proxies from it, loads the app with `Remote.connected === false`
(`Remote.adopt(..., live=false)`), and dials in the background. Retries are the
document's (`Remote.reconnect()`), as after any disconnect. A changed device
trips the §10.14 guard on its first frame and refreshes the cache for the next
start. `tests/tui/test-rung5-offline.sh`. Not covered: offline start of a
device-SERVED document (§10.3 source needs the link), and option 2 (pinned
shipped module) — wait for a store-packaged app to need it. Fixed on the way:
`Remote.reconnect()` re-opened without the first connect's TLS options — it now
reuses them (`adopt(..., opts)`), which offline start depends on.

## 5. Bluetooth — the first real app is BLE

**QtBluetooth has no WASM backend.** So under 3.A, BLE must come from the
browser side:

| Route | Android | iOS | Desktop |
|---|---|---|---|
| Web Bluetooth (in-page) | Chrome: yes | **no** (Safari has none) | Chrome/Edge: yes |
| Capacitor BLE plugin (`@capacitor-community/bluetooth-le`) | yes | yes | n/a |
| 3.B native `Qore.Bluetooth` | yes | yes | yes (BlueZ on Linux) |

Web Bluetooth extra limits: `requestDevice` needs a user gesture + a
chooser dialog; no passive scanning (`requestLEScan` behind a flag); every
service must be declared up front in `optionalServices`.

Making BLE work under 3.A = a **WASM backend for `Qore.Bluetooth`**: same
QML/JS API surface (`import Qore.Bluetooth` / `require('qore:bluetooth')`),
C++ shim forwarding via emscripten to a JS adapter over the Capacitor plugin
(or Web Bluetooth where present). API mismatches to settle: scan semantics,
handle stability (the `===`-stable cached QObject rule from bluetooth.md),
CCCD writes (Capacitor exposes `startNotifications`, not raw descriptors —
the "raw Qt CCCD recipe" needs a mapping).

Under 3.B BLE is free — the existing plugin. NB the GATT tier is still not
hardware-validated (bluetooth.md); a phone app is the first real test.

### 5.1 BLE as a state-seam transport?

If the device runs qorejs, the state seam could ride a GATT
characteristic pair instead of wss — no LAN, no TLS/Origin/mDNS problems.
Needs: the peripheral role on the device (`Qore.Bluetooth` v1 is central
only — deferred), framing over MTU-sized writes, flow control. If the
device does NOT run qorejs (plain BLE peripheral firmware), there is no
seam — the phone app talks GATT directly from `app.qml`, and §2's pair
collapses to just `app.qml` + a BLE profile module.

## 5.2 Where the web-network problems actually come from

Origin checks, mixed content and webview cert trust bite only when **the
page itself opens a socket to a remote host**. They vanish when the link is
not IP (BLE), or when the native side opens the socket (3.B: the native
`QWebSocket` is not subject to browser rules, and the existing
`remote-shared.js` TLS knobs pin a self-signed device cert).

| Use case | 3.A (WASM) | 3.B (native) |
|---|---|---|
| standalone BLE app | none: engine+patcher in-page, BLE via adapter | none, if UI↔engine is an in-app bridge; a loopback server instead needs a per-launch token (any app can reach 127.0.0.1) |
| phone as device UI, link = BLE | none | none |
| phone as device UI, link = Wi-Fi | **all of §6** (page-owned WebSocket) | TLS pin (existing knobs) + discovery only |

Remaining non-web issues: platform permissions (Android 12+
`BLUETOOTH_SCAN`/`CONNECT`; iOS `NSBluetoothAlwaysUsageDescription`, the
local-network prompt + declared Bonjour services for mDNS); BLE link
security (bonding/LE Secure Connections + an app-level token, replacing the
wss admission token); background BLE limits on iOS.

Open: 3.B's UI↔engine bridge. QtWebView's JS→native messaging is thin
(verify on 6.8); fallbacks are a loopback ws with a random port + token, or
a Capacitor native shell (real bridge) hosting `qore-runtime` as a library.

## 6. Shared blockers (any phone home over IP)

- `--serve-state` Origin check rejects the webview origin — needs an
  explicit allowlist.
- https page ⇒ no `ws://` to the LAN — wss with a pinned device cert or a
  private CA.
- discovery: mDNS/DNS-SD (Avahi via `Qore.DBus` device-side; zeroconf
  plugin app-side).

## 7. Decision (2026-10-06): one app, three hosts — not one artifact

Chase single **source**, not single binary. The commitment:

- One `app.qml` + `device.qml` pair (the import-is-the-seam rule), one
  `Wui` vocabulary, one sync core / frame protocol / patcher — shared by
  every home.
- **No** single-WASM-artifact distribution in v1 (payload tax,
  interpreter-only, no dlopen, asyncify surgery, BLE adapters anyway) and
  **no** native Qt mobile shell in v1 (platform port before first user).

Order:

1. Ship what exists — device-hosted `--serve-web`; the browser on the
   phone IS the mobile app (PWA wrap only if store presence is needed).
2. Offline-tolerant `import Device` (§4) — needed by every future home.
3. 3.B (native Qt) only when a BLE-first app demands it — `Qore.Bluetooth`
   already exists there; validates the GATT tier on hardware.
4. 3.A (WASM host) last, when "one artifact everywhere" justifies the tax.

Guard rail: the §4.1 mix must not seduce into per-object homes early.
Keep apps degenerate — all UI one home, all data the other — until
something actually hurts.

## 8. Spikes (cheapest first)

1. Qt Core+Qml(+WebSockets) for WASM; boot a static qorejs runtime; run the
   state-seam client against a desktop `--serve-state`, log frames to the
   console. Proves engine + seam, no renderer.
   **DONE (2026-10-09).** Qt 6.8.2 `wasm_singlethread` + emsdk 3.1.50
   (`~/dev/emsdk`; emsdk holds ONE `upstream/` at a time — switch versions via
   `./emsdk install <v> && activate`, tarballs cached). What landed (all
   `EMSCRIPTEN`/`Q_OS_WASM`-guarded, desktop untouched, suite green):
   `NativeBindings::registerBuiltin` (static module table consulted before the
   dlopen walk — the §3.A static-plugin seam); root CMake wasm cut (plugins
   forced OFF, qore-qml/log/tui/wui/cli-web/qoreml skipped, qore-core STATIC,
   `qt_add_executable`); the WebSocket CLIENT wrapper compiled into the binary
   as builtin `qore:httpserver` (SSL knobs compiled out — no QSsl on wasm);
   no-argv wasm main (`app/qorejs/wasm-mode.*`) evaluating qrc
   `wasm-spike.js`, device address from the page's `?ws=`. Verified
   end-to-end: headless Chrome connects to a desktop `--serve-state`, `iface` +
   `dump` frames log to the console; peer log shows the browser-Origin peer.
   Payload ~6 MB on disk as first reported was a ZFS-compressed `du`
   figure — the real RelWithDebInfo (`-g3`) `.wasm` is tens of MB; measure
   a stripped Release build before quoting a payload. Known inert under
   wasm: `QProcess` (Qt has none — excluded + global unregistered), TLS
   knobs, ping/pong, handshake headers (browser WS owns the handshake —
   `QOREJS_REMOTE_TOKEN` can't work from wasm; `QOREJS_ALLOW_ORIGIN` on the
   peer is the gate). Expected boot noise: Sys/Fs/Crypto/Bytes/Mime + Log
   alias errors (qore-qml/log not linked — milestone C needs them static).
2. In-page frame bridge: `wui-sync` → patcher without a socket; TodoMVC
   renders locally.
   **DONE (2026-10-09).** `build-wasm/todo-wasm.html` renders
   `examples/wui/todo.qml` in the page: `WuiSync` runs in the wasm engine,
   the UNMODIFIED `lib/web/wui.js` in the page, frames cross by function call.
   Pieces: `lib/wui` built STATIC under EMSCRIPTEN and linked into qorejs
   (`import Wui` resolves from the static plugin — needs an explicit
   `QT_STATICPLUGIN` define, because Qt only adds it inside `qt6_add_plugin`,
   which `qt_add_qml_module` skips when `PLUGIN_TARGET` is the pre-created
   backing target; without it the init object's `Q_IMPORT_PLUGIN` can't
   link); `WuiInPageChannel` (`app/qorejs/wasm/`) satisfies `Page.channel`'s
   duck-type — `send()` → `window.__qoreWuiOnFrame`, embind
   `qoreWuiSend` → `message()`; page hands `wui.js` a ~10-line fake
   WebSocket through `opts.WebSocket`; `?app=wui` selects the host
   (`wasm-wui.js`). Two timing rules learned: (a) the page side must exist
   before the module boots — `qtLoad` runs `main()` (first schema/env/dump
   frames) long before it resolves, so the channel installs
   `window.__qoreWuiSend` itself from C++ (`EM_ASM`, `Module` in scope) and
   drains what the page queued — waiting for `qtLoad` lands past WuiSync's
   env timeout ("refused inbound frame — unexpected env"); (b) inbound
   delivery is QUEUED to a later loop turn, socket-like — the page answers
   inside an outbound `send()` (env request → reply), and a synchronous emit
   re-enters WuiSync mid-send. Verified headless (CDP, real time): first
   paint ~300 ms after navigation; add a todo by keyboard → `ins` round
   trip, toggle → count updates, hash filter links → `loc` up / `prop`+`rm`
   down. Not covered: hooks/`Element.scripts` (TodoMVC uses neither — the
   bridge is frame-agnostic, so expected to hold), Session isolation (the
   document runs on the main engine), SSR (no server).
3. BLE: either `Qore.Bluetooth` under Qt for Android against a real board
   (3.B), or a Capacitor BLE adapter called from a WASM shim (3.A).
4. Offline `import Device` (§4 option 1).
