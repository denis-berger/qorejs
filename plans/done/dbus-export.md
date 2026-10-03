# D-Bus service-side export

Status: LANDED (2026-09-06). Planned inline in CLAUDE.md.

## Status record (moved from CLAUDE.md, 2026-10-04)

Verbatim copy of the CLAUDE.md "Open topics" entry, moved here to keep
CLAUDE.md short. CLAUDE.md keeps a short summary + the rules that bind new code.

- **D-Bus service-side export LANDED (2026-09-06)** — the `Qore.DBus` plugin's
  second half: exporting JS-callable methods ON the bus, not just calling them.
  One generic surface over Qt's public `QDBusVirtualObject` (no private
  `QMetaObjectBuilder`): `new DBusConnection('session'|'system')` wraps the
  SHARED `sessionBus()/systemBus()` handle, `exportObject(path, {interface,
  methods})` registers a virtual object whose `handleMessage` decodes each
  call's args per the declared `in` signature (shared `DbusMarshal` — the
  decode chain extracted from `js-dbus-interface.cpp`), dispatches to the JS
  `call`, and marshals the reply per `out`. Declarative QML face is sugar over
  the same engine: `DBusConnection { DBusObject { DBusMethod {...} } }`
  registers each object at its own `componentComplete` (children first — and
  a registration failure there is a `qWarning`, never a `throwError`, quirk
  #28). Error contract: a JS `throw` replies `io.qorejs.Error.JsError`; a
  `{__dbusError, message}` return replies the named error. Tracker+GcPin live
  on the connection while ≥1 object is exported (HttpServer shape — answers
  keep the loop alive; the handle itself is Cpp-parented, no pin needed).
  Four findings worth keeping. (a) **`registerVirtualObject` does NOT answer
  `org.freedesktop.DBus.Introspectable.Introspect` for you** — the call is
  dispatched into `handleMessage` like any method; the object must reply with
  its own `<node>`-wrapped XML (python-dbus proxies limp through without it,
  but every well-behaved client introspects). (b) **A `QQmlListProperty`
  append callback runs MID-CREATION** — never `setParent()` there
  (`setParent_helper` segfaults inside `QQmlObjectCreator`); store the
  pointer, QML sets the parent link before any `componentComplete` fires.
  (c) **`QQmlListProperty(ctor)`'s `data` argument is what the callbacks
  receive** — passing `&m_list` while casting `list->data` to the owner type
  reads garbage members (`std::bad_alloc` on first append); pass `this` for
  both. (d) **v1 signatures are scalar-only** (`b y n q i u x t d s o g v`);
  containers and `h` are rejected at export time — extend `DbusMarshal` when
  something needs them. Integers are never rounded (JS `1.5` for `u` is an
  `InvalidArgs` reply); `x`/`t` above 2^53 are documented-lossy. Tests:
  `tests/test-dbus-export.js` + `tests/helpers/dbus-client.py` (the INVERSE
  of the roundtrip pattern: qorejs is the service, an out-of-process python
  client asserts typed replies incl. `dbus.UInt32`-ness and both error-reply
  names) + `tests/fixtures/dbus-export.qml` (both faces, one helper).
  First consumer deferred to the Bluetooth work: a BlueZ `Agent1`
  fixed-passkey pairing agent (replacing a dendrite python tool) — Qt 6
  removed its pairing-agent API, which is why raw D-Bus export exists at all;
  the future `Qore.Bluetooth` plugin (Qt6::Bluetooth, same BlueZ D-Bus
  backend bleak uses) depends on this seam.
