// The LOCAL implementation of the same `SystemInfo` interface the client
// codegens from a remote device. Same properties, same signal, same methods —
// so examples/device/app.qml (and tests/tui/rung5-check.qml) run against this
// with no flags and no server:
//
//   QML_IMPORT_PATH=examples/device/local qorejs examples/device/app.qml
//
// Two rules make a local module substitutable for a generated one:
//
//  1. **Methods return Promises.** Remotely a call is a round trip, so the
//     generated proxy returns a Promise and every caller writes `.then(...)`.
//     A local method that returned a bare value would break those callers, so
//     it resolves an already-settled Promise instead. (Resolve it INSIDE a
//     method invoked from script — V4 only registers a firing reaction when
//     `.then` runs inside an evaluate, quirk #33.)
//
//  2. **Writes go through `set<Name>()`.** The generated proxy exposes a setter
//     rather than a writable binding (a binding would echo every streamed
//     update back as a write). Local code keeps the same shape.
//
// This file is the honest version of "the same document runs locally" — the
// claim is only worth making if something demonstrates it.
import QtQml

QtObject {
    id: root

    // Same state the device publishes.
    property string systemDescription: "qorejs device (synthetic, local)"
    property real cpuTemperature: 40.0
    property string model: "CM4"
    property bool ledOn: false

    signal temperatureAlarm(real temp)

    // Same call shape as the generated proxy: always a Promise.
    function toggleLed() {
        root.ledOn = !root.ledOn;
        return Promise.resolve(root.ledOn);
    }
    function getLed() { return Promise.resolve(root.ledOn) }
    function echo(a, b) { return Promise.resolve(String(a) + ":" + String(b)) }
    function boom() { return Promise.reject(new Error("kaboom")) }

    // Same write shape: a function, not a binding.
    function setLedOn(v) { root.ledOn = v }
    function setSystemDescription(v) { root.systemDescription = v }
    function setCpuTemperature(v) { root.cpuTemperature = v }

    // The local "hardware": the same synthetic ramp device.qml runs, so the
    // dashboard looks alive without a second process.
    property var _tick: Timer {
        interval: 500; running: true; repeat: true
        onTriggered: {
            var t = root.cpuTemperature + 5;
            if (t > 85) t = 40;
            root.cpuTemperature = t;
            if (t >= 80) root.temperatureAlarm(t);
        }
    }
}
