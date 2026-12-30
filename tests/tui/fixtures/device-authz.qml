// examples/device/device.qml with an `_acl`: who may do what (plans/021-remote-authz.md). `_`: it is
// not published. It holds only if the host has logins (QOREJS_REMOTE_TOKENS, ACL).
//
// A role is a name, none includes another, so each member lists all that may. `*` is for the rest.
//   ro     reads, calls echo; no `secret`, no temperatureAlarm
//   ops    also writes ledOn, calls toggleLed, gets the alarm
//   admin  all, `secret` and reboot() too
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
