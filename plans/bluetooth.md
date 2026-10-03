# Qore.Bluetooth — BLE central

Status: v1 central LANDED (2026-09-07); GATT tier not hardware-validated.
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
