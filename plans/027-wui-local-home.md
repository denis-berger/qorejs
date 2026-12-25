# WUI local home — the engine on the phone

Status: §7 DECIDED (2026-10-06) — one source, three hosts. LANDED: the
device-hosted home (2026-10-07), §4 option 1 offline start (2026-10-09), the
3.A WASM host through milestone C + IDBFS offline start (2026-10-09/12), §6
token pairing + device-served wss first cut, device-side mDNS announce
(2026-10-12), client-side `--discover` / `mdns:` (2026-10-12), private CA
(`qorejs-ca`) and the gate trusting Avahi's host name (2026-12-14). Open: §6
per-device public certs (DNS-01), no discovery from a browser page; BLE (§5, spike 3 — device side ready 2026-10-19, Android routes §5.3). Continues `plans/020-wui.md` §3 (option A) and §4.1 (the home axis / "the
mix").

## 1. Idea

Run the `import Wui` document on the phone (or any client), not on the
device. Device data stays on the device behind the existing **state seam**
(`--serve-state` + `import Device`, `plans/009-tui-remote.md` §6). The UI is homed
where the interaction is; the data is homed where the hardware is. That is
020-wui.md §4.1's "mix", with the cut placed at the `Device` import.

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
handle stability (the `===`-stable cached QObject rule from 025-bluetooth.md),
CCCD writes (Capacitor exposes `startNotifications`, not raw descriptors —
the "raw Qt CCCD recipe" needs a mapping).

Under 3.B BLE is free — the existing plugin. The central GATT tier is
validated against a phone since 2026-10-19 (025-bluetooth.md).

### 5.1 BLE as a state-seam transport?

If the device runs qorejs, the state seam could ride a GATT
characteristic pair instead of wss — no LAN, no TLS/Origin/mDNS problems.
If the device does NOT run qorejs (plain BLE peripheral firmware), there is no
seam — the phone app talks GATT directly from `app.qml`, and §2's pair
collapses to just `app.qml` + a BLE profile module.

Device side UNBLOCKED (2026-10-19): the peripheral role exists outside
`Qore.Bluetooth`, straight over BlueZ D-Bus — `lib/bluez-gatt.js` (GATT
server: read/write/notify, every connect/subscribe/write reaches the script)
+ `lib/bluez-advertisement.js` (connectable advertising; beacons incl. LE
Coded). Both phone-checked 2026-10-20 (025-bluetooth.md); the C++ elements
`GattServer` / `LEAdvertisement` in `Qore.Bluetooth` (2026-10-21) are the
same thing with a QML door.

Seam profile (sketch): one qorejs service, RX characteristic
(write-without-response, phone → device) + TX characteristic (notify,
device → phone). Frames length-prefixed and chunked to MTU−3; flow control
= write-without-response credits or a periodic ack. An app-level token
(first frame) replaces the wss admission token; bonding (BlueZ `Agent1`,
open in 025-bluetooth.md) for link encryption. `remote-state-host.js` gets a
second link kind (BLE beside ws); the frame protocol is unchanged.

### 5.3 The Android side (2026-10-20)

The phone is the central. Three routes, by cost:

1. **WASM page in Chrome + Web Bluetooth.** The milestone-C host
   (`wui-wasm.html`) already runs the engine in-page; the page's JS opens
   the link via `navigator.bluetooth` and feeds bytes into the existing
   in-page bridge where the WebSocket was. No `Qore.Bluetooth` on WASM
   needed for the seam — the engine only sees bytes. No §6 problems (not IP).
   Limits: user gesture + chooser, services declared in `optionalServices`,
   no passive scan (no beacon RX), no PHY control (no Coded). **Chrome only —
   Android System WebView has no Web Bluetooth**, so it does not survive a
   Capacitor wrap.
2. **Capacitor shell + `@capacitor-community/bluetooth-le`.** Same JS
   adapter, second backend: passive scan (`requestLEScan`, manufacturer
   data ⇒ beacon RX), no chooser, iOS too, store distribution. Verify:
   whether it can scan extended advertisements.
3. **Native Qt for Android (3.B).** `Qore.Bluetooth` as-is (QtBluetooth's
   Android backend = `BluetoothLeScanner`/`BluetoothGatt` via JNI); dlopen
   is allowed on Android. Costs: Android Qt build + packaging, the
   QtWebView↔engine bridge (§5.2 open), runtime `BLUETOOTH_SCAN`/`CONNECT`.
   Verify: Android `ScanSettings` defaults to `setLegacy(true)`, hiding
   extended/Coded advertisements — if Qt's backend does not clear it, Coded
   RX needs a JNI patch.

Which route for which need:

| Need | Route |
|---|---|
| state seam, phone UI ↔ qorejs device | 1 for the spike, 2 for distribution |
| `app.qml` talks GATT to non-qorejs firmware | WASM `Qore.Bluetooth` backend (§5 adapter mapping) or 3 |
| beacon RX / LE Coded on the phone | 2 if it scans extended, else 3 |

Next: spike 3 (§8.3) — design, LE Coded findings and the PHY probe there.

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
  explicit allowlist. **Exists:** `QOREJS_ALLOW_ORIGIN` (used by the wasm
  smoke); still the ONLY gate for a browser peer without authz.
- **Admission for a page that holds a token — DONE (2026-10-12).** On an authz
  device (`QOREJS_REMOTE_TOKENS`) a browser used to need the login cookie,
  refused at the upgrade otherwise — the gate assumed "a browser has no token
  to say hello with", false for the wasm client. Now
  (`installAuth(..., helloIdentifies)`, state seam only): an EXPLICITLY
  allow-listed foreign Origin without a session passes the upgrade and must
  `hello` (5 s timer, pending cap, `lookupPrincipal` all apply); the own page
  keeps refuse-then-login. The wasm page pairs: an `unauthorized` refusal
  reaches it via the wasm-only `WasmPage.notify` → `__qoreOnHostEvent`, it
  asks for the token once, stores it in localStorage per `?ws=` endpoint and
  feeds `QOREJS_REMOTE_PRINCIPAL_TOKEN` in `preRun`; a token the device later
  turns down is dropped and the form re-asks (also over a cached offline
  start). Not with a legacy `QOREJS_REMOTE_TOKEN` (needs a Bearer header).
  Tests: `test-wui-rung0.sh` (gate, incl. `--serve-web` unaffected),
  `test-wasm-offline-start.sh` §6 (browser pairing).
- **wss — DECIDED (2026-10-12): device-served page first.** A page can't pin
  a cert, only use one the browser already trusts. First cut: the device
  serves the wasm page itself over https (self-signed, accepted once), so the
  wss is same-origin. Later, when a deployment needs it: a private CA on the
  phones (fleets/staff), or per-device public certs (DNS-01, a
  `*.plex.direct`-style service we would run).
  **First cut LANDED (2026-10-12).** The wasm build emits `build-wasm/web/`
  (page payload only + an `index.html` opening `?app=remote`), served by
  `--serve-state ... --web-root build-wasm/web` under `QOREJS_TLS_CERT/_KEY`
  — no server change. `wui-wasm.html` writes `?ws=` back as a full URL
  before boot (one value for `wasmDeviceUrl()` and the token store): absent
  ⇒ the page's own origin with its port spelled out, wss from https; a bare
  host:port takes the page's scheme. The own page on an authz device probes
  `/_qore/session` before booting (a refused upgrade is just a 1006 to the
  engine) and logs in at `/_qore/login` — the identity is the HttpOnly
  cookie, the token never stored; foreign pages keep localStorage pairing.
  Limits: ~~the page can't load while the device is down~~ (service worker
  LANDED 2026-10-12, but only with a trusted cert — see the SW spike below);
  ~~a cookie that
  expires mid-session surfaces as a reconnect loop until reload~~ (fixed
  2026-10-12: the engine reports link up/down via `WasmPage.notify`
  `connected`/`disconnected`; while down, the own page probes
  `/_qore/session` with 1→15 s backoff — 401 shows the login form, 200 or
  link-up stops probing; test §7 "expired mid-link"); a device
  reached by a NAME other than its own `<hostname>.local` is foreign to the
  gate (`sameOriginLiteral`) — list it in `QOREJS_ALLOW_ORIGIN`. Test:
  `test-wasm-offline-start.sh` §7.
  **Own mDNS name trusted (2026-10-12):** `literalAuthority` also accepts
  `ownMdnsName()` = first hostname label + `.local` (what Avahi announces).
  Rebinding needs attacker-controlled resolution; `.local` is link-multicast
  only (RFC 6762), and a link-local mDNS spoofer already reaches the device
  directly — so this equals auto-listing the name. Covers the upgrade, login
  and `trustedHost` (SSR). Test: `test-wui-rung0.sh` §3 (raw upgrade with a
  `Host` override).
  **Avahi's own host name trusted too (2026-12-14):** two devices with one
  host name on a LAN — Avahi renames the second's host (`cm4-2.local`)
  without touching the kernel's, so the page was served at a name the gate
  refused as foreign. `ownMdnsNames()` = `ownMdnsName()` + what
  `Server.GetHostNameFqdn` reports, asked ASYNCHRONOUSLY (`callAsync`, at
  `installAuth` and then at most every 30 s while the gate is used; a sync
  call would hang every request on a hung avahi-daemon — the binding has no
  call timeout). Re-asked after Avahi is seen (re)started or running again.
  Only `<label>.local` is accepted from the reply. Test:
  `test-mdns-restart.sh` §6 (fake-avahi.py `FAKE_AVAHI_HOSTNAME`).
- **Service worker for the device-served page — SPIKED (2026-10-12),
  Chrome 154 headless, LAN IP origin, `--serve-state --web-root`:**
  | origin | SW register | offline reload |
  |---|---|---|
  | `http://<lan-ip>` | no API (not a secure context) | — |
  | https self-signed, user clicked through (`thisisunsafe`) | `SecurityError: An SSL certificate error occurred when fetching the script` | — |
  | same, CDP `Security.setIgnoreCertificateErrors` | same SecurityError | — |
  | https, cert TRUSTED (`--ignore-certificate-errors-spki-list` = valid chain) | ok | page served from cache |
  | `--ignore-certificate-errors` (test-only flag) | ok | ok — **masks the real behavior** |
  So a click-through self-signed cert can never install a SW: offline
  page load needs the private-CA or public-cert path. Firefox / iOS Safari
  not probed. A smoke for it must model trust with the SPKI-list flag, not
  `--ignore-certificate-errors` (which `test-wasm-offline-start.sh` uses).
  Payload to cache: `qorejs.wasm` ~35 MB (RelWithDebInfo; ~8.4 MB stripped).
  **LANDED (2026-10-12):** `app/qorejs/wasm/sw.js`, copied into
  `build-wasm/web/` only, registered by the own page (`wui-wasm.html`
  `start()`; `data-sw="ready"` once cached). Network first (no drift between
  page, engine and device), a cached copy answers on a network error or
  after 5 s without response headers; precaches the payload on install
  with `cache: "no-cache"` (revalidate ⇒ 304 against the HTTP cache), and
  the page registers it only after `qtLoad()` resolves — so the first visit
  downloads `qorejs.wasm` ONCE (§8 asserts page ~2.7 MB / worker ~300 B via
  resource-timing `transferSize` read over CDP in each target). Build fix
  alongside: the `web/` copy was a POST_BUILD step that skipped asset-only
  edits; now a stamped `qorejs-wasm-web` target. Never handles
  `/_qore/`, non-GET or cross-origin. Self-signed click-through: registration
  refused, logged with `console.info`, behavior unchanged. Test:
  `test-wasm-offline-start.sh` §8 (SPKI-pinned trust).
  **Payload size (2026-10-12):** web/ wasm = `wasm-opt -Oz --strip-debug`
  of the RelWithDebInfo build (35.0 MB: 22.3 MB DWARF + 3.1 MB `name` ->
  8.4 MB; 12 s, only on a relink) + gzip -9 siblings that `serveStatic`
  sends as `Content-Encoding: gzip` (2.66 MB on the wire, §8 asserts
  < 4 MB). Remaining 8.4 MB = 7.6 MB code + 1.8 MB data, mostly Qt; next
  lever would be a feature-trimmed Qt-for-wasm build. Brotli not measured.
- https page ⇒ no `ws://` to the LAN — wss with a pinned device cert or a
  private CA. (Device-served first cut above.)
- discovery: mDNS/DNS-SD (Avahi via `Qore.DBus` device-side; zeroconf
  plugin app-side). **Device side LANDED (2026-10-12):**
  `remote-shared.js` `announceMdns()` — all three serve hosts register
  `_qorejs._tcp` (TXT `mode=state|web|screen`, `scheme=ws|wss|tcp`) via
  Avahi's D-Bus API after binding. Default on for a wildcard bind only
  (`QOREJS_MDNS=0|1`, `QOREJS_MDNS_NAME`, default `<hostname> (<mode>)`).
  Collisions: a same-host one is a synchronous AddService error, a LAN one a
  StateChanged 3 — both rename via GetAlternativeServiceName (≤10). Needed a
  binding extension: `QDBusInterface.call/callAsync(..., signature)` with a
  container encoder (arrays incl. `ay`/`aay`, dicts, structs) + a fix
  (`y`/`n`/`q` went out as `i`: `QVariant(ushort)` picks the int ctor).
  Tests: `tests/tui/test-mdns.sh` (live Avahi; SKIPs without),
  `test-dbus-roundtrip.js` typed calls.
  **Client side LANDED (2026-10-12):** `qorejs --discover [s]` (browse via
  `Server2.ServiceBrowserPrepare` + `Start`, race-free) and `mdns:<name>`
  addresses for `--remote-state` / `--remote-ui` (`mdns-endpoint.js` runs
  instead of the client: async resolve, rewrite argv[1], start the client;
  bare host name finds `<host> (<mode>)`; wrong mode refused). Resolves
  candidates × {IPv4 (proto 0/aproto 0), any} in parallel — a miss costs
  Avahi's 5 s timeout. Fixed on the way: replies with `ay`/`as` nested in a
  container recursed until a segfault (Qt reports them as BasicType).
  **Lifecycle LANDED (2026-10-12):** `NameOwnerChanged` on the bus follows
  Avahi starting late (boot order) or restarting — a new EntryGroup per
  generation, older relays ignore (a restarted Avahi reuses group paths);
  Server `StateChanged` leaving 2 (host-name change) resets the group, back
  at 2 re-adds; `GetState` ≠ 2 at announce time waits. A specific bind
  (`QOREJS_MDNS=1`) is announced on the owning interface + its family only
  (`QNetworkInterface` via `Qore.Network`; loopback/unknown ⇒ all).
  Test: `tests/tui/test-mdns-restart.sh` against `fake-avahi.py` on a
  private bus passed as `DBUS_SYSTEM_BUS_ADDRESS` (no root needed).
  ~~Open: wss by address needs a cert naming the address.~~ Covered by the
  private CA below.
- **Private CA — LANDED (2026-10-12).** `app/qorejs-ca/qorejs-ca`, a
  `#!/usr/bin/env qorejs` script installed beside qorejs (workstation-side,
  wraps the openssl CLI): `init` (RSA CA, pathlen 0, `$QOREJS_CA_DIR` default
  `~/.config/qorejs/ca`), `issue <host> [ip...]` (SAN host + host.local +
  IPs, serverAuth, 825 days for iOS), `show`. Test:
  `tests/tui/test-qorejs-ca.sh` (chain, SAN, 0600 keys; wss by IP trusted via
  `QOREJS_TLS_CA` alone; wrong name refused). Browser trust of a CA-issued
  cert is not smoked separately — the SW smoke's SPKI-trusted case covers
  "trusted cert ⇒ SW installs". Open: per-device public certs (DNS-01).
  Remaining §6 unknowns (not blockers): Firefox / iOS Safari service-worker
  behavior; Brotli vs gzip for the wasm payload; no discovery from a browser
  page (`--discover` / `mdns:` are qorejs-client only).
  **QR bootstrap (2026-12-14):** the browser hosts print the page address as
  a QR code on the console at start (`lib/qr.js`, pure-JS encoder, checked
  against segno for all 40 versions x 4 levels x 8 masks and decoded with
  OpenCV; `QOREJS_QR=0|inverse`; one code per interface on a wildcard bind). Covers a headless device with a serial
  console; a display or label would use `qr.toSvg`.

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
   **Milestone C LANDED (2026-10-09)** ahead of that order, as a proof (§8.5):
   the phone-local home runs end-to-end in a browser.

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
   Payload (measured 2026-10-09, spike-2 binary incl. Wui, Qt 6.8.2
   prebuilt kit, Release): **8.5 MB raw, 2.7 MB gzip -9**; `wasm-opt -Oz`
   post-pass only −4% (8.2 / 2.6 MB). (The ~6 MB first quoted was a
   ZFS-compressed `du` reading; RelWithDebInfo `-g3` is ~30 MB.) Link-map
   attribution, pre-optimization code: QtQml/V4 ~3.7 MB, QtCore ~2.6,
   QtQmlModels ~0.4 (pulled by the QtQml builtins, unused by us),
   Network+WebSockets ~0.4, Wui ~0.26, qorejs runtime+bindings ~0.2 — i.e.
   ~85% is Qt itself, ours ~6%. The lever is a source-built Qt with feature
   opt-outs (wasm docs: `-no-feature-qml-list-model`, `-qml-table-model`,
   `-qml-network`, `-mimetype`, … ~10-15%), not our code. In the same class
   as §3.A's "multi-MB" estimate; Qt's own SensorTag demo is 8.6 MB gzip. Known inert under
   wasm: `QProcess` (Qt has none — excluded + global unregistered), TLS
   knobs, ping/pong, handshake headers (browser WS owns the handshake —
   `QOREJS_REMOTE_TOKEN` can't work from wasm; `QOREJS_ALLOW_ORIGIN` on the
   peer is the gate). Expected boot noise: Sys/Fs/Crypto/Bytes/Mime + Log
   alias errors (qore-qml/log not linked — milestone C needs them static).
2. In-page frame bridge: `wui-sync` → patcher without a socket; TodoMVC
   renders locally.
   **DONE (2026-10-09).** `build-wasm/todo-wasm.html` (renamed `wui-wasm.html` in milestone C) renders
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
   Refined 2026-10-20 (§5.1/§5.3): device side ready over BlueZ D-Bus;
   first cut = the state seam over Web Bluetooth in Chrome (route 1).
   **Design (2026-10-31), first cut = route 1:**
   - **Device**: `--serve-state <doc> --ble[=hciN]` adds a BLE link beside
     the ws one (`app/qorejs/ble-seam.js`, qrc; `qore:bluetooth`
     `GattServer` + `LEAdvertisement`, plugin loaded only with `--ble`).
     One service, two characteristics: RX (read + write-without-response +
     write, phone → device) and TX (notify, device → phone). A BLE peer is
     a duck-typed `ws` (`send` / `close` / `message` / `closed`) handed to
     the same accept path as a WebSocket peer, so frames, ACL, log grants
     and hello are unchanged. Legacy 1M connectable advert carrying the
     service UUID (Chrome's chooser filters on it).
   - **No upgrade gate on BLE** ⇒ `--ble` refuses to start without a
     per-peer credentials (`QOREJS_REMOTE_TOKENS` / `_ACL`; the legacy
     `QOREJS_REMOTE_TOKEN` alone leaves hello unchecked): every BLE peer must
     `hello`. Unbonded links carry the token in clear (like plain http;
     warned). **One central at a time**: BlueZ notifies EVERY subscribed
     central (no per-device notify over D-Bus), so a second central that
     touches the seam while one is active is disconnected.
   - **Framing** (`lib/ble-frames.js`, one UMD file for qorejs AND the
     page): chunk = 1 header byte (bit 7 FIN, bits 0–6 seq mod 128 per
     direction) + payload; frame = UTF-8 JSON text. A seq gap or an
     oversized frame (> 1 MiB) is a link error ⇒ close, never a misparse.
     No credits in v1: link-layer ACKs make notifications / write commands
     reliable; the page serializes writes (one in flight — Chrome refuses
     concurrent GATT ops). Measure before adding flow control.
   - **MTU**: JS never sees it. The page READS RX first; the device answers
     `{"v":1,"mtu":N}` (BlueZ passes `mtu` per request). Page chunks to
     `min(mtu−3, 512)`; device notifies up to `mtu−3`. Also the link-up
     handshake: the page reports `connected` only after subscribe + read.
   - **Page / engine**: `?ws=ble:` selects it. The page owns
     `navigator.bluetooth` (a tap = the user gesture; reconnects reuse the
     `BluetoothDevice` without one) and frames with `ble-frames.js`; whole
     text frames cross into the engine over a ws-shaped in-page socket
     (`wasm/in-page-socket.*`, real Qt signals like `JsWebSocketClient`),
     which `remote-state-host.js` uses instead of `WebSocket` for `ble:`.
   - **Secure context**: `navigator.bluetooth` exists only on https or
     localhost — a device-served `http://` page has none. Android dev:
     `chrome://flags/#unsafely-treat-insecure-origin-as-secure`, or the
     §6 wss/https path.
   - **LE Coded (route 1)**: no PHY API in Web Bluetooth; Android's default
     legacy-only scan ⇒ the chooser most likely never sees a Coded-only
     advert; Chromium's `connectGatt` passes no PHY mask ⇒ the link starts
     on 1M. Untested door: a device-initiated LE Set PHY after connect —
     the Pixel 9a controller does Coded (025-bluetooth.md 2026-10-20). Even if it
     works, the link must START in 1M range (keeps, does not reach, Coded
     range). Probe: `scripts/ble-phy-probe.sh` (root, HCI LE Read/Set PHY on
     the live link; btmon shows `LE PHY Update Complete`). Full Coded =
     route 3 (`setLegacy(false)`, `PHY_LE_CODED_MASK`; JNI patch likely).
   - **Done when**: milestone-C flow (proxy, live state, writes, calls)
     over BLE on the Pixel; disconnect ⇒ §4 offline `Device`, reconnect
     works; framing + device link tested on desktop without a radio.
   **Status (2026-10-31): built, desktop-tested. 2026-11-01: phone-checked.**
   `lib/ble-frames.js` (`tests/test-ble-frames.js`); device link
   `app/qorejs/ble-seam.js` + `--ble` (`tests/test-ble-seam.js`, GATT driven
   over the session bus; live BlueZ registration + advert checked on the dev
   box); page + `BleLink` (`tests/tui/test-wasm-ble.sh`: headless Chrome,
   fake `navigator.bluetooth` relaying to a ws device — chooser tap, call
   round trip, MTU-23 chunking, no overlapping writes, drop ⇒
   `connecting…`). Found on the way: `addService` / `addCharacteristic` /
   `addDescriptor` did not keep JS-made children alive (GC freed a
   service ⇒ segfault on the next introspection) — they now parent them.
   **Phone check (2026-11-01, Pixel 9a, Android 17, Chrome 156; dev box as
   the device): PASS** — chooser, hello with the paired token, live state,
   `toggleLed()` round trip; MTU 517. Device-side dump 89 ms after link-up
   (1 ms after the hello). **PHY probe: PASS** — `ble-phy-probe.sh` on the
   live link ⇒ `LE PHY Update Complete`, TX/RX LE Coded; the Pixel accepts a
   device-initiated switch (still starts in 1M range). Fixed on the way:
   - Device: a connect stops BlueZ's connectable advert and 5.82 never
     restarts it ⇒ invisible after the first link until restart.
     `ble-seam.js` cycles the advert after every disconnect.
   - Page: after a phone Bluetooth off/on Chrome fires no
     `gattserverdisconnected` and keeps `gatt.connected` true ⇒ a CCCD-read
     watchdog (10 s idle, 5 s answer). The `BluetoothDevice` is then wedged
     for the page's life (connect "succeeds" with no link, every GATT op
     fails; the chooser returns the same object) ⇒ the page reloads itself
     once and asks for one tap (`getDevices()` would avoid it; behind a flag
     on Android). Connects that hang give up after 15 s.
   - App: `Device.Remote` never redials; `device-app.qml` now retries every
     3 s while down.
   Environment: Android 17 blocks Chrome from the LAN
   (`ERR_LOCAL_NETWORK_PERMISSION_MISSING`) even with the toggle on when
   `ACCESS_LOCAL_NETWORK` carries `REVOKED_COMPAT` / `NEARBY_WIFI_DEVICES`
   is `ignore` — `pm clear-permission-flags … revoked-compat` + `appops set
   … NEARBY_WIFI_DEVICES allow`. The chooser shows a bonded phone's cached
   name (adapter alias), not the advert's LocalName.
   **2026-11-02 — link status, PHY control, connect timing.**
   - `Device.Remote` link status: `state` (connecting / connected /
     reconnecting / offline / stale), `transport`, `endpoint`, `link` (BLE
     `{name, mtu, phy}` from the page via `BleLink.linkInfo()`),
     `lastError`, `since`, `attempts`; opt-in `autoReconnect` (the app's own
     redial Timer is gone). Local stand-ins carry fixed values.
   - PHY: `bt.LePhy` (raw HCI LE Read/Set PHY + PHY Update Complete, no
     libbluetooth; sending needs CAP_NET_RAW). `--ble-phy=<phy>` asks every
     link; the central asks with the seam-level `blephy` control frame
     (`?phy=` on the page, `Remote.requestPhy()` in an app), bounded by
     `--ble-phy-allow`. Phone: 1M ⇄ 2M ⇄ Coded (S2/S8) all switch in ~0.4 s.
     In the first ~25 s after a connect the phone answers HCI 0x2A
     (Different Transaction Collision) after 2–6 s ⇒ retried 3× at 1 s.
   - Connect timing (btmon, unbonded): link-up at 6.4 s, of which ~4.4 s is
     the phone stalling on BlueZ's discovery of the PHONE's GATT database
     (no BlueZ 5.82 knob to skip it); the phone discovers ours in 110 ms;
     the interval moves 11.25 → 45 ms; hello → iface + dump in 80 ms.
     Unbonded phones show a new RPA per connect ⇒ no GATT cache either side.
   **2026-11-29 — bonded reconnect timing** (`scripts/ble-reconnect-timing.sh`:
   btmon capture + a per-connect digest; Pixel 9a, Android 17, Chrome 158,
   dev box on BlueZ 5.82; 6 connects, the last 5 redialed by the page after a
   device-side `bluetoothctl disconnect`).
   - **The bond saves ~0.6 s, none of it in the stall.** Connect event →
     first notification 5.68–5.85 s (unbonded: 6.4 s). Same shape every time:
     the phone's first request at 85–142 ms, a burst to ~750 ms, then NO
     packet either way for ~4.4 s, discovery at 5.2–5.7 s, subscribe →
     hello → first notification in ~70 ms, the dump (~1.4 KB, 6–8
     notifications) done by 5.9–6.6 s.
   - **No pairing, as expected.** The device's SMP Security Request at 0 ms,
     LTK request answered, encrypted at ~290–315 ms.
   - **No GATT cache use.** Each reconnect rediscovers our db: 3 Read By
     Group Type, 17 Read By Type, 4 Find Information requests (~480 ms once
     they start). The RPA still changes per connect (6 distinct in 6);
     BlueZ resolves the identity in its Device Connected event.
   - **Connection interval**: 37.5 ms at connect → 15 ms at ~0.75 s → back
     to 37.5 ms at ~10 s (who asks for each is not visible in this capture).
   - **Redial gap** (disconnect event → next connect event) 3.2–5.9 s (n = 4:
     3.24, 3.92, 5.94, 4.90): `reconnectInterval` 3 s plus the phone's own
     `gatt.connect()`, 0.2–2.9 s. The advert is back 58 ms after the
     disconnect, so it is not what the phone waits for. Drop → live state
     again is thus ~9–12 s.
   - The first connect of the session lasted 8.9 s and ended by the local
     host after ONE 59-byte notification — no token was stored on the page
     (localStorage empty), so this looks like the refused hello → pairing
     form → reload; the next connect came 12.9 s later. Not verified against
     the host log.
   - Found on the way: the phone's Chrome had updated (156 → 158) and the
     `unsafely-treat-insecure-origin-as-secure` entry was gone ⇒
     `navigator.bluetooth` undefined; and a hand-typed `?ws=ble` (no colon)
     becomes `ws://ble:4242` and a white page.
   **2026-11-29 — the 4.4 s stall is the dev box's controller** (Intel AX210,
   `ibt-0041-0041.sfi` build 82122 / 2026.5, firmware-iwlwifi 20260916,
   kernel 7.2.11). Every accepted connection-parameter change holds the
   controller's ACL **TX** for ~4.0–4.5 s; RX keeps flowing.
   - Evidence (btmon): `Number of Completed Packets` for BlueZ's answer
     arrives 4.0–4.5 s after it was queued (e.g. `Latency: 4488 msec`),
     released ~4.4 s after `LE Connection Update Complete`; packets queued
     from ~33 ms before the update instant on are held. All 11 updates in
     the 6 connects — to 15 ms during discovery AND back to 37.5 ms at
     ~10 s (the 0.5 s state notifications are held ~4 s there too).
   - Trigger: the phone (central) runs the LL connection-parameter
     procedure (`LE Remote Connection Parameter Request`, 10–20 ms, later
     37.5 ms); the kernel auto-accepts.
   - Phone side (logcat, `gatt_api`/`bt_bta_gattc`): its GATT client sits
     idle from the char discovery at the update until our answer lands, then
     finishes the whole db in ~0.5 s. No GATT cache file
     (`gatt_hash_<…>` missing) — rediscovery each connect.
   - Not fixable via the kernel's interval limit: with `conn_max_interval`
     11 (debugfs) the phone adapts (asks 7.5–13.75 ms, accepted ⇒ 7.5 ms,
     held 4539 ms again); only the refused request (10–20 ms) left no hold.
     The floor is 7.5 ms, so not every change can be refused.
   - Open: AX210-specific or not — the targets (CM4 / CM3+) carry a
     Cypress/Infineon controller; no second controller to test on yet.
     Recheck with `scripts/ble-reconnect-timing.sh` on a target (look for
     `Latency:` > 500 ms in the NOCP events after each update).
   **2026-11-29 — GATT cache: two BlueZ Database Hash bugs; fixed, the
   stall is gone.** Android (robust caching) reads our Database Hash and
   loads `/data/misc/bluetooth/gatt_hash_<HEX of the value read>`; after a
   discovery it stores the db under `gatt_hash_<its own Database::Hash()>`
   (AOSP `bta_gattc_cache.cc` / `database.cc`, written for any peer, linked
   to the address only if bonded). The two never matched, so every connect
   rediscovered — and that discovery is what makes the phone request 15 ms,
   i.e. the AX210 hold above. BlueZ 5.82 (unfixed on master):
   - `src/shared/gatt-db.c` `gen_hash_m` skips attributes with no stored
     value (`if (!attr || !attr->value) return;`) before its type switch, so
     CCCD / CUD / … — hashed as handle + type by the spec — are left out.
     Proof: the hash on air (`9307ac76…`) equals the spec CMAC over our db
     minus those descriptors; with them it is `025dedaa…`.
   - `src/shared/crypto.c` `bt_crypto_gatt_hash` returns the AF_ALG CMAC
     MSB first and `db_hash_read_cb` sends it as is; the value is a 128-bit
     integer sent LSB first (Android reverses, so does Zephyr).
   Patched `bluetoothd` (both fixes, run from a scratch build in place of
   the stock daemon; `systemctl mask --runtime bluetooth` first, D-Bus
   activation restarts it otherwise): the first connect discovers once and
   Android stores the db; every reconnect after (3 of 3) reads hash +
   server features only (0 group / 3 type requests), NO connection update,
   so no TX hold — first write 1.05–1.09 s, dump done 1.5–2.8 s (was
   5.7 s / 5.9–6.6 s). Drop → live ≈ 5 s, nearly all redial gap.
   Both fixes: `patches/bluez5_utils/0001-shared-fix-GATT-Database-Hash.patch`
   (`-p1` on bluez 5.82; laid out for Buildroot's `BR2_GLOBAL_PATCH_DIR`).
   Consequences: a device image needs the BlueZ fix or Android
   rediscovers each connect; the fix also
   changes the hash once, so phones redo discovery a single time. Worth an
   upstream patch (linux-bluetooth). A bonded phone is not required for the
   hash file itself, only for the address link.
   Found on the way: `--ble` does not re-register its GATT app / advert
   when `bluetoothd` restarts (watch `org.bluez` NameOwnerChanged).
   **2026-11-29 — redial backoff.** `Device.Remote` redials
   `reconnectDelay` (250 ms) after a drop, doubling per attempt up to
   `reconnectInterval` (3 s, now the cap). Phone (page console, a hook on
   `__qoreBleOpen`): first redial 261 ms after the page saw the drop, then
   +0.5/+1/+2/+3 s while that dial was pending (the page keeps one dial at
   a time and drops the rest); `gatt.connect()` 1.2 s ⇒ redial gap ≈ 1.4 s
   (was 3.9–5.2 s). With the BlueZ patch: drop → live ≈ 2.5 s.
   **2026-11-29 — `--ble` survives a bluetoothd restart.** The BlueZ
   elements (`JsBluezObject`) watch `org.bluez`; a registered one whose
   daemon goes turns `Lost` (`registered` false, `active` + export kept)
   and registers anew once the name is back, retrying while the new
   daemon's adapter is not up yet. bluetoothd calls Release on adverts on
   its way down, so a Release while registered waits 1 s for the name to go
   before it counts. The seam ends a live link and logs both edges. Checked
   with `systemctl restart bluetooth` (advert + GATT back, the page
   reconnected without a tap) and `tests/test-bluez-restart.js` against
   `tests/helpers/fake-bluez.py`.
   Next: upstream + Buildroot BlueZ patch; the AX210 hold on a target
   controller (now only hit on a first connect / cache miss).
4. Offline `import Device` (§4 option 1). **DONE** — `--remote-state`
   (2026-10-09, §4 status) and the wasm host (2026-10-12, item 5 below).
5. **Milestone C — the phone-local home end-to-end (DONE 2026-10-09).**
   `examples/wui/device-app.qml` (a Wui `Page` touching the device ONLY via
   `import Device`) runs in the browser's wasm engine, rendered in-page
   (spike 2), its proxies generated by the REAL `remote-state-host.js` from a
   desktop `--serve-state examples/device/device.qml` (spike 1's transport):
   `wui-wasm.html?app=remote&ws=host:port` (the page, renamed from
   `todo-wasm.html`; `?doc=qrc:/...` picks another embedded document). The
   SAME file runs device-hosted under `--serve-web --device` — §7's "one
   source" demonstrated on two homes. Verified headless (CDP): connected +
   first paint ~320 ms, live `cpuTemperature` updates, `temperatureAlarm`
   signal → handler, `toggleLed()` Promise round trip, device log records
   arriving through `Log.inject`; boot console clean.
   What it took: lib/qore-qml + lib/log STATIC under wasm (same
   `QT_STATICPLUGIN` recipe as Wui) so `Sys`/`Fs`/`Crypto`/`Bytes`/`Mime`/
   `Log` exist; `lib/device-remote.qml` lost a dead `import Qore.HttpServer`
   (no type used — the socket arrives through `adopt`); `remote-state-host.js`
   accepts `qrc:`/`:/` app documents and hands a Wui Page the `WuiChannel`
   global as its initial `channel` when the host installed one; wasm
   `?app=remote` entry (`runWasmRemoteState`); and a latent root-CMake bug
   fixed — the wasm `Network WebSockets` component append ran BEFORE the
   `set(QOREJS_QT_COMPONENTS Core Qml)` that reset it, so it worked only off
   a warm cache.
   **Offline start + page knobs DONE (2026-10-12).** `wui-wasm.html`'s
   Emscripten `preRun` mounts IDBFS at `QOREJS_DEVICE_CACHE` (default `/idb`)
   and loads it BEFORE `main()` (`addRunDependency`), and maps
   `?env.NAME=value` query params onto `ENV` — `QOREJS_*` names only, never
   `QOREJS_REMOTE_TOKEN`/`QOREJS_REMOTE_PRINCIPAL_TOKEN` (a secret in a URL
   leaks); `?env.QOREJS_DEVICE_CACHE=` empty disables the cache, and a failed
   mount turns it off rather than caching to memory. Link: `-lidbfs.js -sFORCE_FILESYSTEM=1`,
   `QT_WASM_EXTRA_EXPORTED_METHODS "FS,ENV,addRunDependency,removeRunDependency"`
   (ONE comma string — a CMake list is split into bogus em++ inputs). Writes
   land in memory FS, so `remote-state-host.js` calls the wasm-only global
   `WasmFs.persist()` (`FS.syncfs(false)`) after each cache rename. Verified
   headless (CDP, one profile across two Chrome runs): online visit caches the
   iface; restart with the device DOWN renders the app from the cache
   (`link: connecting…`); a fresh profile offline renders nothing. Now a
   smoke: `tests/tui/test-wasm-offline-start.sh` (`QOREJS_WEB_SMOKE=1`; also
   covers a nested custom cache dir and the empty-disables case).
   Open, not blocking: Origin allow-list is the only admission gate (no
   handshake headers from a browser WebSocket — §8.1).
