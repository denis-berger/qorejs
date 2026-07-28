// Headless client harness for the rung-5 seam, CONCURRENCY-SAFE variant.
//
//   qorejs --remote-state host:port tests/tui/rung5-check-concurrent.qml
//
// Same job as rung5-check.qml, but every assertion here is peer-LOCAL, so N of
// these may run against one --serve-state device at the same time.
//
// rung5-check.qml cannot: its method/write checks go through `toggleLed()` and
// `ledOn`, and there is exactly ONE `ledOn` on the device shared by every peer.
// Two peers toggling it interleave — the second one back gets `false` and fails
// an assertion that assumes exclusive ownership of device state. That is the
// fixture over-claiming, not a seam defect: the device executes both calls and
// each peer receives the value its own call actually produced.
//
// Mechanics proven here:
//   stream  — device NOTIFY -> proxy property -> onXyzChanged (read-only, shared)
//   signal  — device temperatureAlarm -> proxy onTemperatureAlarm (broadcast)
//   method  — echo(token, "x") -> Promise resolves with THIS peer's token back.
//             A pure function of its arguments, so it is exclusivity-free, and
//             the unique token makes it a stronger multi-client check than
//             toggleLed: a MethodReturn correlated to the wrong call, or a reply
//             fanned out to the wrong peer, fails it.
//
// Not covered here (single-client tests own them): two-way writes and any
// method that mutates shared device state.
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
