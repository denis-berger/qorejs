import QtQml

// The device half of the local Device back (--device, plans/027-wui-local-home
// §2/§4). A synthetic ramp with a writable prop, a method and a signal —
// everything the generated bridge has to carry. Driven by
// test-wui-rung1.sh §14 through fixtures/wui-device-app.qml.
QtObject {
    id: root

    property string systemDescription: "synthetic device (local back)"
    property real cpuTemperature: 40.0
    property bool ledOn: false
    property string _secret: "private"       // `_`-prefixed: never on the interface

    signal temperatureAlarm(real temp)

    function toggleLed() {
        root.ledOn = !root.ledOn;
        return root.ledOn;
    }
    function echo(a, b) { return String(a) + ":" + String(b) }

    property var _tick: Timer {
        interval: 200; running: true; repeat: true
        onTriggered: {
            var t = root.cpuTemperature + 5;
            if (t > 85) t = 40;
            root.cpuTemperature = t;
            if (t >= 80) root.temperatureAlarm(t);
        }
    }
}
