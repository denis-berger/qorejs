// Headless client harness for the rung-5 POC (no Screen/terminal). Imports the
// hand-written Device proxy module and asserts the four seam mechanics against a
// running serve-state.js. Exits 0 on all-pass, 1 on timeout/failure.
//
//   QML_IMPORT_PATH=examples/device/proxy qorejs tests/tui/rung5-check.qml host:port
//
// Mechanics proven:
//   stream  — device NOTIFY -> proxy property -> onXyzChanged fires here
//   method  — proxy.toggleLed() -> Promise resolves with the MethodReturn value
//   signal  — device temperatureAlarm -> proxy onTemperatureAlarm
//   write   — proxy.setLed(false) reaches the device (verified via getLed()
//             read-back, since the echo is provenance-suppressed and never
//             streams back to us)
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

    property var _kick: Connections {
        target: Remote
        function onConnectedChanged() {
            if (!Remote.connected) return;
            // method call: toggle returns the new ledOn (true from initial false)
            t.sys.toggleLed().then(function (v) {
                if (v !== true) { console.log("FAIL toggleLed returned " + v); Qt.exit(1); return; }
                console.log("PASS method toggleLed()->" + v);
                t.gotCall = true; t.check();
                // two-way write: flip it back to false, confirm via read-back
                t.sys.setLed(false);
                t.sys.getLed().then(function (w) {
                    if (w !== false) { console.log("FAIL write: getLed()->" + w); Qt.exit(1); return; }
                    console.log("PASS two-way write getLed()->" + w);
                    t.gotWrite = true; t.check();
                });
            }).catch(function (e) { console.log("FAIL call: " + e.message); Qt.exit(1); });
        }
    }

    property var _guard: Timer {
        interval: 6000; running: true
        onTriggered: {
            console.log("FAIL timeout temp=" + t.gotTemp + " call=" + t.gotCall + " alarm=" + t.gotAlarm + " write=" + t.gotWrite);
            Qt.exit(1);
        }
    }
}
