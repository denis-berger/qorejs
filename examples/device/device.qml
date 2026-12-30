// A device for `qorejs --serve-state`: its properties, signals and functions are what a client sees
// (docs/tui/15-device-state.md). It knows nothing of the network.
import QtQml

QtObject {
    id: root

    // The name of the type for clients. Without it: the name of the file.
    objectName: "SystemInfo"

    property string systemDescription: "qorejs device (synthetic)"
    property real cpuTemperature: 40.0

    // Nobody can set this one.
    readonly property string model: "CM4"

    // A client can set this one.
    property bool ledOn: false

    // onTemperatureAlarm in the client.
    signal temperatureAlarm(real temp)

    // For clients: a call returns a Promise there.
    function toggleLed() { ledOn = !ledOn; return ledOn }
    function getLed() { return ledOn }
    function echo(a, b) { return a + ":" + b }        // arg round-trip
    function boom() { throw new Error("kaboom") }      // rejects the client Promise

    // `_`: not for clients. Functions of the device itself, such as one that reads a file, need it.
    function _secret() { return "never reachable from a client" }

    // From 40 to 85, 5 degrees each 500 ms: an alarm each time it gets above 80. The log is on the
    // terminal of the server.
    property var _tick: Timer {
        interval: 500; running: true; repeat: true
        onTriggered: {
            var t = root.cpuTemperature + 5
            if (t > 85) t = 40
            root.cpuTemperature = t
            if (t >= 80) { console.warn("device: temperatureAlarm", t); root.temperatureAlarm(t) }
        }
    }

    Component.onCompleted: console.log("device: loaded", systemDescription)
    onLedOnChanged: console.log("device: ledOn ->", ledOn)
}
