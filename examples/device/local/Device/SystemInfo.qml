// The `SystemInfo` of a remote device, without one: app.qml runs with it as it is, and no server:
//
//   QML_IMPORT_PATH=examples/device/local qorejs examples/device/app.qml
//
// Two things have to be as in the proxy that is generated for a remote one:
//
//  - Methods return a Promise, since callers write `.then(...)`.
//  - A property is written with set<Name>(). A binding would send every update back.
import QtQml

QtObject {
    id: root

    property string systemDescription: "qorejs device (synthetic, local)"
    property real cpuTemperature: 40.0
    property string model: "CM4"
    property bool ledOn: false

    signal temperatureAlarm(real temp)

    function toggleLed() {
        root.ledOn = !root.ledOn;
        return Promise.resolve(root.ledOn);
    }
    function getLed() { return Promise.resolve(root.ledOn) }
    function echo(a, b) { return Promise.resolve(String(a) + ":" + String(b)) }
    function boom() { return Promise.reject(new Error("kaboom")) }

    function setLedOn(v) { root.ledOn = v }
    function setSystemDescription(v) { root.systemDescription = v }
    function setCpuTemperature(v) { root.cpuTemperature = v }

    // The same ramp as in device.qml.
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
