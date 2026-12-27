# Qore.Bluetooth — BLE central

Status: v1 central LANDED (2026-09-07); GATT tier validated against a phone
(2026-10-19); beacons TX/RX incl. LE Coded LANDED (2026-10-19,
`lib/bluez-advertisement.js`); GATT peripheral LANDED (2026-10-19,
`lib/bluez-gatt.js`); both modules phone-checked (2026-10-20); pairing
agent LANDED and phone-bonded (2026-10-21, `lib/bluez-agent.js`);
`LEAdvertisement`, `GattServer`, `PairingAgent` QML/JS elements LANDED
(2026-10-21).
Records below.
No separate design doc existed — planned inline in CLAUDE.md.

## Status record (moved from CLAUDE.md, 2026-10-04)

Verbatim copy of the CLAUDE.md "Open topics" entry, moved here to keep
CLAUDE.md short. CLAUDE.md keeps a short summary + the rules that bind new code.

- **`Qore.Bluetooth` — BLE central (2026-09-07)**, `plans/` n/a (planned inline).
  The second rung of making qorejs the dendrite tooling runtime: ~6 python
  tools + the HIL suite lean on bleak, and Qt 6.8's Bluetooth module rides the
  SAME BlueZ D-Bus backend for central when BlueZ >= 5.42 — so the plugin is a
  faithful bleak replacement, not a reimplementation. v1 scope is **central
  only**: discovery/observer (manufacturer data, RSSI), connect, service +
  detail discovery, characteristic read/write (three write modes), descriptor
  read/write with the RAW Qt CCCD recipe for notifications (no sugar —
  `writeDescriptor(c.cccd(), "\x01\x00")`). Deliberately OUT: the peripheral
  role, and pairing — Qt 6 removed its pairing-agent API entirely, which is why
  the D-Bus export seam above exists; a BlueZ `Agent1` fixed-passkey agent over
  `DBusConnection` is the deferred follow-up (it replaces dendrite's
  `ble_agent.py`, shared by flash/HIL/ble_console).
  **Subclass vs composition splits the class set.**
  `JsBluetoothDiscoveryAgent` SUBCLASSES `QBluetoothDeviceDiscoveryAgent`, so
  its `Q_ENUM`s and `finished`/`canceled`/`errorOccurred` come free (quirk #1);
  every GATT class is COMPOSITION (`QLowEnergyController`'s ctors are private —
  `createCentral` is the only door), so their enums are mirrored with
  `= Qt::X` initializers (SslProtocol pattern) and every signal is relayed as
  an own clean-typed one. Three findings worth keeping. (a) **A value-type
  signal argument cannot cross to JS** — `QBluetoothDeviceInfo`,
  `QLowEnergyCharacteristic`, `QLowEnergyDescriptor` are all value types, so
  each such signal is intercepted and re-emitted with a QObject HANDLE:
  `deviceDiscovered` → `deviceFound(device)`, `characteristicChanged(char,
  ArrayBuffer)`. That is the plugin's one naming deviation from Qt, and it is
  forced, not stylistic. (b) **A value-type member goes stale**: a handle
  created at discovery holds a COPY, so the service re-looks-up
  `m_svc->characteristic(uuid)` and `refresh()`es the handle before every
  re-emission; handles are cached by uuid so a signal's handle is `===` the
  `characteristics()` handle (the identity a JS `if (c !== mine) return` guard
  needs). (c) **`manufacturerData()` returns hex strings, not ArrayBuffers** —
  the binary-data rule covers direct QByteArray returns/signal args, but a
  QByteArray nested inside a `QVariantMap` does not reliably convert at the V4
  boundary. Tracker+GcPin edges: agent while scanning, controller while
  `state != Unconnected` (driven off the state EDGE — Qt ignores a
  `connectToDevice()` while already connecting), service while
  `RemoteServiceDiscovering`. `mtu()` is always -1 on Linux (BlueZ D-Bus does
  not expose the negotiated ATT MTU) — documented, not engineered around.
  Two smaller facts the build turned up. Debian ships the module in
  **`qt6-connectivity-dev`** (Bluetooth+NFC together), not a `qt6-bluetooth-dev`;
  and `QLowEnergyDescriptor` has **no `isReadable()`/`isWritable()`** on 6.8
  (only `isValid`/`type`/`value`), unlike the characteristic. Also confirmed at
  runtime: enum values land FLAT on the metaobject wrapper
  (`QLowEnergyService.WriteWithoutResponse`, not `.WriteMode.…`), the agent's
  `Q_FLAG(DiscoveryMethods)` registers the underlying enum too (so
  `agent.LowEnergyMethod` resolves through inheritance), and every pinned value
  matched the docs.
  Tests: `tests/test-bluetooth.js` (`// requires: bluetooth`) is two tiers —
  hardware-free (namespace shape, enum pins incl. the non-obvious
  `Error.UnknownError === 100` and `ServiceError.CharacteristicReadError === 5`,
  `Bluetooth.central(null)` TypeError, pure agent surface) always runs; the
  live tier is env-gated (`QOREJS_BT_SCAN=1` asserts `finished`, never a device
  COUNT — a quiet room must not flake; `QOREJS_BT_ADDR=<addr>` walks GATT
  end-to-end). `tests/helpers/bt-peripheral.py` is a best-effort PyQt6
  peripheral peer (BlueZ may refuse advertising without experimental flags).
  Examples: `examples/bluetooth-scan.js`, `examples/bluetooth-gatt.js`.
  **Coverage status: the scan tier is validated live** (real adapter, 15+
  devices, names/RSSI/manufacturer-data decoded through the handle path — which
  is the value-type mechanism, the main design risk). **The GATT tier is NOT
  yet exercised against hardware**: no reachable peripheral accepted a
  connection during the build session — `bluetoothctl connect` failed on the
  same boards, so it is environmental, not the plugin — and a same-adapter
  local peripheral cannot serve as a loopback peer (BlueZ will not connect an
  adapter to itself), which is the real limit of `bt-peripheral.py`. Validate
  read/write/notify against a live board before trusting that half.
  Buildroot: `BR2_PACKAGE_QOREJS_BLUETOOTH` default n (selects
  `qt6connectivity`; the image also needs bluez_utils for a live adapter).
  Deferred beyond pairing: peripheral role, and a `ble-console` (Nordic UART
  char-at-a-time shell) — that one needs a raw-stdin story JS does not have
  (`LocalTerminal` is QML/Tui-only, no `QSocketNotifier` binding).

- **GATT tier validated on hardware (2026-10-19).** Peer: a Pixel 9a running
  nRF Connect's sample GATT server (advertised via its Advertiser tab with
  service `fff0`; a GATT server config alone does not advertise). Central
  walk, read, write + read-back, CCCD `0x0100` + notify, clean disconnect
  all PASS — `tests/test-bluetooth.js` tier `QOREJS_BT_NRF=<name|service>`
  (restores the First Name value it overwrites). Phones advertise from a
  rotating random address, so the tier and `examples/bluetooth-gatt.js`
  match by name or advertised service, not only by address. Findings:
  (a) **a full detail discovery of every service kills the link on
  Android**: the phone's LE Audio services (`1849` …) stall a value read,
  BlueZ answers `NoReply` and drops the connection. Walk unknown peers with
  `SkipValueDiscovery` (the example now does, one service at a time) and
  read what you need. (b) **Qt 6.8.2 bug, worked around in the binding**:
  `discoverServiceDetails(SkipValueDiscovery)` queues no jobs of its own,
  then tests `!jobs.isEmpty()` on the controller-WIDE queue and flags
  `jobs.last()` as the discovery's end. From a `characteristicRead`/
  `Written` handler the finished job is still queued (popped after the
  emit), so the flag lands on it and the new service never reports
  `RemoteServiceDiscovered`. `JsLowEnergyService::discoverDetails` defers
  SkipValueDiscovery one loop turn; a read/write issued just before the
  call still races (documented, not engineered around).
- **Peripheral role probed (2026-10-19), not yet bound.** Qt 6.8.2's
  default Linux peripheral backend is BlueZ D-Bus (`GattManager1` +
  `LEAdvertisingManager1`; the kernel-HCI one only with
  `QT_BLUETOOTH_USE_KERNEL_PERIPHERAL`) — no root, no bluetoothd `-E` on
  BlueZ 5.82. `tests/helpers/bt-peripheral.py` (PyQt6) had never run (three
  PyQt6 enum/type spellings, fixed) and now serves a phone: connect, read,
  write, notify PASS. Two gaps a binding must design around: **`connected`
  never fires** (only `disconnected` does), and **CCCD writes do not reach
  Qt** — BlueZ handles `StartNotify` itself, so neither `descriptorWritten`
  nor a subscribe event tells the script a central is listening. Qt's
  D-Bus peripheral backend appears in 6.7 (unverified); the project floor is
  6.5, so a peripheral binding needs a version gate.

- **Beacons TX/RX + LE Coded — LANDED (2026-10-19).** Decision: advertising
  BYPASSES Qt (user-approved): Qt 6.8's BlueZ advertiser
  (`qleadvertiser_bluezdbus.cpp`) sets Type/ServiceUUIDs/ManufacturerData/
  LocalName/Includes/intervals only — no ServiceData, no SecondaryChannel
  (PHY), raw data "not supported, ignoring" — and Qt has no PHY API at all.
  So `lib/bluez-advertisement.js` (plain JS, decided over a `qore:` name)
  exports `org.bluez.LEAdvertisement1` over `qore:dbus` and registers it;
  option names = BlueZ property names. Needed `Qore.DBus` export to serve
  properties (`Get`/`GetAll`/`Set`-with-`set`, `Introspect`,
  `propertiesChanged()`), `ArrayBuffer` in `v` as `ay`; on the way, a
  decoder bug: top-level `y`/`n`/`q` replies reached JS as strings.
  BlueZ's handshake (traced with `QDBUS_DEBUG=1`): `GetManagedObjects`
  (UnknownMethod is fine — it falls back) → `GetAll` → `Set TxPower`
  (the chosen power; writable on purpose) → `RegisterAdvertisement` reply;
  `PropertiesChanged` refreshes the payload in place. Hardware facts
  (Intel BT 5.4 adapter, BlueZ 5.82, Pixel 9a + nRF Connect peer):
  `btmgmt phy` shows `LECODEDTX LECODEDRX` selected by default;
  `LEAdvertisingManager1` reports `SupportedSecondaryChannels`
  1M/2M/Coded, `MaxAdvLen` 251, TxPower -34..7 — no bluetoothd `-E`.
  (a) **TX coded verified by the phone** (LE Coded / LE Coded) — for a
  `bluetoothctl` advertisement with the same properties; the MODULE's own
  beacon: phone-checked 2026-10-20, see (e). (b) **An
  extended advertisement with a name is invisible on Coded**: BlueZ moved
  `LocalName` into the scan response, `Properties: 0x0002` (scannable),
  empty advertising data (btmon) — phones don't request scan responses
  on Coded; the module refuses extended + name. Scannable extended +
  advertising data = kernel `Invalid Parameters (0x0d)` (spec: no AdvData
  in scannable extended PDUs). (c) **RX coded needs nothing**: the kernel
  scans 1M + Coded when selected; btmon showed the phone's
  `Primary PHY: LE Coded` reports reaching an ordinary discovery (the
  phone's Secondary PHY came out 1M despite nRF Connect set to Coded).
  PHY of a report is invisible above HCI (Device1 has no PHY property).
  (d) Race: `register()` right after another advertisement's `update()` +
  `unregister()` → kernel `Failed (0x03)`; 300 ms gap fixes it;
  documented, not retried (would mask parameter refusals).
  (e) **Phone check 2026-10-20 (Pixel 9a, nRF Connect)**: the coded beacon
  is seen on LE Coded, but as "broadcast" its counter never moved. btmon:
  every `update()` makes BlueZ re-add the set (mgmt Add Ext Adv Params +
  Data, adv disable/enable), and the kernel gives a NON-connectable set a
  fresh non-resolvable random address each time — the phone saw a new
  device per second, each frozen at its first payload. Connectable
  (`Type: "peripheral"`, `Properties: 0x0001`, `Own address type:
  Public`) keeps one address: one entry, counter moving (verified).
  `examples/bluetooth-beacon.js` now advertises connectable; the module
  documents the rule. A static "broadcast" beacon is unaffected.
  `Device.serviceData()` added (hex, like `manufacturerData()`).
  Tests: `tests/test-bluez-advertisement.js` (validation always;
  `QOREJS_BT_ADV=1` registers legacy/1M/2M/Coded), `test-dbus-export.js`
  properties stage, `test-dbus-roundtrip.js` `Small` (y/n/q). Example:
  `examples/bluetooth-beacon.js`. Install LANDED (2026-10-19): installs as
  `<prefix>/lib/qorejs/js/qorejs/bluez-advertisement.js` (only with
  `QOREJS_BUILD_DBUS`) → `require("qorejs/bluez-advertisement")`;
  `tests/test-install-js.sh`. Per-packet RX (every advertisement, with PHY)
  would need HCI monitor access (root/CAP_NET_RAW) — not planned.

- **GATT peripheral — LANDED (2026-10-19), phone-checked (2026-10-20).** Decision
  (user): BlueZ D-Bus, not Qt `createPeripheral()` — Qt 6.8's BlueZ
  peripheral backend never emits `connected`, surfaces no subscribe
  (BlueZ answers StartNotify itself), serves reads from a stored value (no
  read callback), advertises legacy-only, and needs Qt >= 6.7 (floor 6.5).
  `lib/bluez-gatt.js` registers with `GattManager1.RegisterApplication`:
  an ObjectManager root + one export per service / characteristic /
  descriptor; names are BlueZ's. Every event reaches JS: `ReadValue`
  (options carry `device`, `offset`, `mtu`), `WriteValue` (`type`
  command/request), `StartNotify`/`StopNotify`, and connect/disconnect via
  a wildcard `Device1.Connected` subscription. `notify()` pushes only while
  subscribed (PropertiesChanged on `Value` — BlueZ turns it into ATT).
  Needed in `Qore.DBus`: container types in exported method signatures,
  `objectManager: true` (GetManagedObjects from the registered child
  exports, typed — `a{oa{sa{sv}}}` via registered QMap metatypes), and
  `DBusConnection.subscribe(service, path, iface, member, cb)` with empty
  = any, callback `(args, path)`. Delayed replies LANDED (2026-10-21):
  `async: true` export methods get a reply handle (resolve/reject, NoReply
  on GC), so ReadValue/WriteValue handlers may return a Promise (no C++
  awaiting — quirk #33 sidestepped; Qt's in-process loop refuses delayed
  replies, so the test calls via gdbus on the session bus — `bus:
  "session"` option, BlueZ's policy blocks it on the system bus). Not done:
  `InterfacesAdded` (export the tree before registering);
  `AcquireWrite`/`AcquireNotify` (fd passing). Tests:
  `tests/test-bluez-gatt.js` drives its own exported tree over the system
  bus exactly as BlueZ would (no radio) + `QOREJS_BT_GATT=1` registers
  with BlueZ; `test-dbus-export.js` tree + wildcard stages. Example:
  `examples/bluetooth-peripheral.js` (connectable "qorejs", fff1
  read/notify counter, fff2 write). Phone check 2026-10-20 (Pixel 9a,
  nRF Connect): read, subscribe, notify ticks, writes (echoed into fff1),
  unsubscribe, disconnect all reached the script. Found: no `connected`
  event — a phone connects from a fresh random address, so BlueZ CREATES
  the Device1 object already connected (`InterfacesAdded`), no
  `PropertiesChanged`; `onConnection` now watches both (re-verified).

- **`LEAdvertisement` element — LANDED (2026-10-21).** Asked for a
  declarative beacon in QML (the JS module needs the qorejs `require`, so
  no `qoreml`). Decision: a C++ element in the `Qore.Bluetooth` plugin
  talking to BlueZ over QtDBus directly (plugin now links Qt6::DBus — Qt
  Bluetooth's Linux backend already depends on it), rather than a `.qml`
  wrapper over `Qore.DBus` (its `DBusInterface` is not creatable from QML;
  binding-driven updates clumsy). Both doors (`import Qore.Bluetooth`,
  `require('qore:bluetooth').LEAdvertisement`). Properties = BlueZ's,
  lowerCamel; `active` is the wish, a state machine (Idle / Registering /
  Registered / Unregistering) follows BlueZ and reconciles; changes while
  registered coalesce into one PropertiesChanged per turn (a binding IS the
  update). Presence = assigned, and "" counts as absent for
  `secondaryChannel` / `localName` (a conditional binding must be able to
  mean legacy). Failures emit `errorOccurred` and drop `active`; never
  thrown (no engine for a QML-created element's setter). `type` defaults to
  "peripheral" (the address rule). Findings: a typed array nested in a
  QVariantMap arrives as `{ "0": b0, ... }` — decoded; an ArrayBuffer as
  QByteArray. Test: `tests/test-le-advertisement.js` (session bus, read
  back by gdbus; `QOREJS_BT_ADV=1` live coded register / update /
  unregister). `examples/bluetooth-beacon.qml` rewritten on it (also runs
  under `qoreml`). The JS module stays (Promise API). Not done: the same
  for the GATT server / agent. Phone check 2026-10-21 (Pixel 9a, nRF
  Connect): `bluetooth-beacon.qml coded` seen on LE Coded, counter moving
  with the binding.
- **`GattServer` + `PairingAgent` elements — LANDED (2026-10-21).** Same
  decision as LEAdvertisement, for the other two modules. Shared base
  `JsBluezObject` (active / registered state machine, bus / adapter,
  tracker + GcPin, errorOccurred / released; LEAdvertisement moved onto
  it); shared `BluezUtil` (bytes, UUIDs, addresses). Requests (GATT read /
  write, agent decisions) are a signal carrying a `JsBluezRequest`:
  `resolve` / `reject` now, or `defer()` and answer later — the element
  form of the modules' Promise handlers without C++ awaiting a Promise
  (quirk #33); a deferred one collected unanswered answers Failed.
  Unanswered defaults as in the modules (serve / store; agent rejects).
  GattServer exports ONE virtual object with SubPath for the whole tree;
  the tree is read at registration, `value` stays live and a change is a
  notification while `notifying`. GATT strings are UTF-8 text, advertising
  strings hex (each module's precedent). Tests:
  `tests/test-gatt-server.js` (QML fixture `fixtures/gatt-server.qml` +
  JS-built tree, gdbus incl. `gdbus monitor` for notifications and faked
  Device1 signals; `QOREJS_BT_GATT=1` live), `tests/test-pairing-agent.js`
  (`QOREJS_BT_AGENT=1` live default agent). Example
  `examples/bluetooth-peripheral.qml`. Phone check 2026-10-21 (Pixel 9a,
  nRF Connect, `bluetooth-peripheral.qml 600 secure`): connect /
  disconnect, fff1 reads, subscribe + ticking notifications, fff2 write
  echoed, fff3 after passkey pairing — all reached the document. Finding:
  a bond removed on ONE side only makes pairing happen at connect (phone
  still bonded: it encrypts at once; host still bonded: it asks for
  security at once, and the phone's re-pair fails) — remove both sides;
  on a clean slate the passkey came only at the fff3 read. BlueZ sent
  StopNotify only after the phone's next reconnect, so `notifying` can
  outlive a disconnect. Not done: GC-of-a-deferred-request test.
  Phone check 2026-12-26 after the review of plan 030 (Pixel 9a, nRF Connect,
  `bluetooth-peripheral.qml 300 secure`): fff3 read after passkey pairing. The
  first try failed, the PC still had an old pairing with the phone (the finding
  above); after its removal it worked. Not tried: a wrong passkey. Found in the
  system log: BlueZ sends notices such as `DisplayPasskey` and `Cancel` without
  wanting an answer, and the elements answered all the same, which the bus
  dropped with a "Rejected send message" line. Fixed (2026-12-27):
  `BluezUtil::answer()` / `refuse()` send only what the caller wants; test
  `notices` in `tests/test-bluetooth-binding.sh`.

- **Pairing agent — LANDED, phone-bonded (2026-10-21).**
  `lib/bluez-agent.js` exports `org.bluez.Agent1` and registers it with
  `AgentManager1` (`RegisterAgent` + optional `RequestDefaultAgent`);
  handler names are BlueZ's. Prerequisite landed in `Qore.DBus`: delayed
  replies — an `async: true` export method gets a JS-owned
  `JsDBusPendingReply` (resolve/reject; first answer wins; `NoReply` when
  GC drops it unanswered), so a handler can answer later or from a Promise
  without C++ awaiting one (quirk #33 sidestepped). Same switch made GATT
  `ReadValue`/`WriteValue` handlers Promise-capable. Findings: (a) Qt's
  in-process loop refuses delayed replies ("local-loop message cannot have
  delayed replies") — only answers given before the function returns reach
  a same-process caller; tests call from gdbus. (b) BlueZ's system-bus
  policy refuses a user's calls to `Agent1` / `GattCharacteristic1` — the
  out-of-process tests run on the session bus (`bus: "session"` option).
  (c) A thrown non-Error (`throw gatt.error(...)`) reaches the export as a
  plain return value — on an async method it would never be answered; both
  modules catch on every path. Policy: a missing request handler REJECTS
  (only the fixed `Passkey`/`PinCode` options answer by themselves).
  Tests: `tests/test-bluez-agent.js` (fixed passkey, sync/Promise/error()
  answers, value checks, notices, Release; `QOREJS_BT_AGENT=1` registers as
  default with the real BlueZ), `test-dbus-export.js` async stage,
  `test-bluez-gatt.js` Promise stage. Example: `bluetooth-peripheral.js
  secure` (`fff3` `encrypt-authenticated-read`, DisplayOnly agent printing
  the passkey). Not done: a `pair(address)` helper for the central side
  (`Device1.Pair` via `callAsync` hits Qt's 25 s default call timeout while
  the user types); `Trusted` handling.
  Phone check 2026-10-21 (Pixel 9a, nRF Connect, `bluetooth-peripheral.js
  secure`): read of fff3 answered `Insufficient Authentication`, the phone
  started SMP (KeyboardDisplay vs our DisplayOnly, MITM + SC = passkey
  entry), BlueZ called `DisplayPasskey`, the passkey typed on the phone
  bonded, and the retried read reached the handler. The bond lists under
  the phone's identity address (RPA resolved via IRK), while the read's
  `options.device` still names the connection's RPA path. A mistyped
  passkey shows as `Pairing Failed: Confirm value failed (0x04)` in btmon,
  then the phone disconnects; each attempt draws a new passkey.
