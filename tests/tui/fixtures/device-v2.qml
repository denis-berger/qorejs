// A CHANGED device: examples/device/device.qml plus one extra property, so its
// InterfaceDesc hashes differently. Serves the §10.14 version-guard test — a
// client that generated proxies against v1 and reconnects here must refuse.
import QtQml

QtObject {
    id: root

    objectName: "SystemInfo"

    property string systemDescription: "qorejs device (synthetic, v2)"
    property real cpuTemperature: 40.0
    readonly property string model: "CM4"
    property bool ledOn: false

    // The interface change.
    property int uptimeSeconds: 0

    signal temperatureAlarm(real temp)

    function toggleLed() { ledOn = !ledOn; return ledOn }
    function getLed() { return ledOn }
    function echo(a, b) { return a + ":" + b }
    function boom() { throw new Error("kaboom") }

    property var _tick: Timer {
        interval: 500; running: true; repeat: true
        onTriggered: {
            var t = root.cpuTemperature + 5
            if (t > 85) t = 40
            root.cpuTemperature = t
            root.uptimeSeconds = root.uptimeSeconds + 1
        }
    }
}
