// rung5-check.qml for several clients at once.
//
//   qorejs --remote-state host:port tests/tui/rung5-check-concurrent.qml
//
// The device has one `ledOn`, which they would take from each other. So here is only what each has
// for itself: values, the alarm, and echo(token, "x"), whose answer would be another one if it went
// to the wrong client.
import QtQml
import Device

QtObject {
    id: t

    property bool gotTemp: false
    property bool gotCall: false
    property bool gotAlarm: false

    // Peer-local identity — no coordination with the device or the other peers.
    property string token: "p" + Math.floor(Math.random() * 1000000000)

    property SystemInfo sys: SystemInfo {
        onCpuTemperatureChanged: {
            if (cpuTemperature > 0 && !t.gotTemp) { t.gotTemp = true; console.log("PASS stream cpuTemperature=" + cpuTemperature); t.check(); }
        }
        onTemperatureAlarm: function(temp) {
            if (!t.gotAlarm) { t.gotAlarm = true; console.log("PASS signal temperatureAlarm=" + temp); t.check(); }
        }
    }

    function check() {
        if (gotTemp && gotCall && gotAlarm) { console.log("RUNG5 ALL PASS"); Qt.exit(0); }
    }

    // The host adopts an already-open socket before this document loads, so
    // Remote.connected is true by the time we get here — no waiting for a signal.
    Component.onCompleted: {
        t.sys.echo(t.token, "x").then(function (v) {
            if (v !== t.token + ":x") { console.log("FAIL echo returned " + v + " (want " + t.token + ":x)"); Qt.exit(1); return; }
            console.log("PASS method echo()->" + v);
            t.gotCall = true; t.check();
        }).catch(function (e) { console.log("FAIL call: " + e.message); Qt.exit(1); });
    }

    property var _guard: Timer {
        interval: 6000; running: true
        onTriggered: {
            console.log("FAIL timeout temp=" + t.gotTemp + " call=" + t.gotCall + " alarm=" + t.gotAlarm);
            Qt.exit(1);
        }
    }
}
