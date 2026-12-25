// A device with a per-peer `_acl` — the fixture for the authz tests
// (plans/021-remote-authz.md). Same shape as examples/device/device.qml (a plain
// QtObject whose QMetaObject is the interface), plus:
//
//   - `property var _acl` — the member→required-role map. It is `_`-prefixed, so
//     it is dropped from the wire by the `_` floor (the device never publishes
//     its own policy). Inert unless the HOST is authz-configured
//     (QOREJS_REMOTE_TOKENS/ACL); with no principals there are no roles to check.
//
// Roles are FLAT (compared by name, no hierarchy), so a member that several
// roles may touch lists them all as an array. `*` is the default required role
// for members not named explicitly.
//
//   ro   — read the published state, call echo; cannot write ledOn, cannot call
//          toggleLed/reboot, never sees `secret`, never receives temperatureAlarm.
//   ops  — ro's reads PLUS writing ledOn, calling toggleLed, receiving the alarm.
//   admin— everything (each rule lists admin), including `secret` and reboot().
import QtQml

QtObject {
    id: root
    objectName: "AuthzDevice"

    // Default-published state (the `*` rule ⇒ ro).
    property string systemDescription: "authz device (synthetic)"
    property real cpuTemperature: 40.0
    readonly property string model: "CM4"

    // read: ro|admin, write: ops|admin. ro sees it as non-writable; ops/admin
    // may set it.
    property bool ledOn: false

    // admin-only read ⇒ hidden from ro and ops entirely (not in their iface, and
    // a `set` on it from them is "no property", not "forbidden" — no existence
    // disclosure, §5).
    property string secret: "admin-only"

    signal temperatureAlarm(real temp)        // signal: ops|admin (ro never receives)

    function echo(a, b) { return a + ":" + b }
    function toggleLed() { ledOn = !ledOn; return ledOn }   // ops|admin (mutates ledOn)
    function reboot() { return "rebooting" }                // admin
    function getSecret() { return secret }                  // admin (read-back for the write test)

    // The policy itself. `_`-prefixed ⇒ off the wire. Array values let a member
    // name more than one role (flat roles have no implicit hierarchy): `ops` is a
    // SUPERSET of `ro`, so the `*` baseline lists both, and only the members that
    // NARROW name fewer roles.
    property var _acl: ({
        "*":                ["ro", "ops", "admin"],
        "reboot":           "admin",
        "toggleLed":        ["ops", "admin"],
        "getSecret":        "admin",
        "secret":           { read: "admin", write: "admin" },
        "temperatureAlarm": { signal: ["ops", "admin"] },
        "ledOn":            { read: ["ro", "ops", "admin"], write: ["ops", "admin"] }
    })

    // Document-internal (the `_` floor must still hold under authz).
    function _secret() { return "never reachable" }

    // Slow temperature ramp so a peer subscribed to the alarm can observe it.
    property var _tick: Timer {
        interval: 500; running: true; repeat: true
        onTriggered: {
            var t = root.cpuTemperature + 5
            if (t > 85) t = 40
            root.cpuTemperature = t
            if (t >= 80) root.temperatureAlarm(t)
        }
    }
}
