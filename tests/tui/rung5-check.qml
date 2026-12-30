// What a device and its app do with each other, without a screen:
//
//   qorejs --remote-state host:port tests/tui/rung5-check.qml
//
//   stream  a value changes there, and onXyzChanged runs here
//   method  toggleLed() gives a promise of its answer
//   signal  temperatureAlarm arrives
//   write   setLedOn(false) arrives: getLed() asks, as the value here changes at once
import QtQml
import Device

QtObject {
    id: t

    property bool gotTemp: false
    property bool gotCall: false
    property bool gotAlarm: false
    property bool gotWrite: false

    property SystemInfo sys: SystemInfo {
        onCpuTemperatureChanged: {
            if (cpuTemperature > 0 && !t.gotTemp) { t.gotTemp = true; console.log("PASS stream cpuTemperature=" + cpuTemperature); t.check(); }
        }
        onTemperatureAlarm: function(temp) {
            if (!t.gotAlarm) { t.gotAlarm = true; console.log("PASS signal temperatureAlarm=" + temp); t.check(); }
        }
    }

    function check() {
        if (gotTemp && gotCall && gotAlarm && gotWrite) { console.log("RUNG5 ALL PASS"); Qt.exit(0); }
    }

    // The host adopts an already-open socket before this document loads, so
    // Remote.connected is true by the time we get here — no waiting for a signal.
    Component.onCompleted: {
        // method call: toggle returns the new ledOn (true from initial false)
        t.sys.toggleLed().then(function (v) {
            if (v !== true) { console.log("FAIL toggleLed returned " + v); Qt.exit(1); return; }
            console.log("PASS method toggleLed()->" + v);
            t.gotCall = true; t.check();
            // two-way write: flip it back to false, confirm via read-back
            t.sys.setLedOn(false);
            t.sys.getLed().then(function (w) {
                if (w !== false) { console.log("FAIL write: getLed()->" + w); Qt.exit(1); return; }
                console.log("PASS two-way write getLed()->" + w);
                t.gotWrite = true; t.check();
            });
        }).catch(function (e) { console.log("FAIL call: " + e.message); Qt.exit(1); });
    }

    property var _guard: Timer {
        interval: 6000; running: true
        onTriggered: {
            console.log("FAIL timeout temp=" + t.gotTemp + " call=" + t.gotCall + " alarm=" + t.gotAlarm + " write=" + t.gotWrite);
            Qt.exit(1);
        }
    }
}
