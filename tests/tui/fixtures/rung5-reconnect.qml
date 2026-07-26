// §10.14's happy path: reconnecting to a device whose interface is UNCHANGED
// must RESUME — the mirror of rung5-guard.qml, which covers the changed-hash
// refusal. The two share one code path (`Remote._checkIface`), so the guard
// test alone can't tell "refuses a changed device" from "refuses every
// reconnect".
//
//   qorejs --remote-state host:port fixtures/rung5-reconnect.qml
//
// Sequence: stream until armed -> the runner kills the device and restarts the
// SAME document on the SAME port -> retry reconnect() until it takes -> assert
// the link is live again AND state moves again (a frozen-but-connected proxy
// would otherwise pass a mere `Remote.connected` check).
import QtQml
import Device

QtObject {
    id: t

    property bool armed: false
    property bool dropped: false
    property bool back: false
    property real frozen: -1        // last value seen while the link was down

    property SystemInfo sys: SystemInfo {
        onCpuTemperatureChanged: {
            if (Remote.connected && cpuTemperature > 0 && !t.dropped) t.armed = true;
            // The resume proof: a fresh value AFTER the reconnect, different
            // from the one the freeze left behind.
            if (t.back && cpuTemperature !== t.frozen) t.pass();
        }
    }

    function pass() {
        t.retry.stop();
        t.guard.stop();
        console.error("RUNG5_RECONNECT_OK frozen=" + t.frozen + " now=" + t.sys.cpuTemperature);
        Qt.exit(0);
    }

    property var _c: Connections {
        target: Remote
        function onDisconnected() {
            if (!t.armed || t.dropped) return;
            t.dropped = true;
            t.frozen = t.sys.cpuTemperature;      // §10.8: values hold here
            t.retry.start();                      // the new device may not be up yet
        }
        // A reconnect onto the same interface must NOT trip the version guard.
        function onInterfaceChanged() {
            console.error("RUNG5_RECONNECT_FAIL guard tripped on an unchanged interface");
            Qt.exit(1);
        }
    }

    property Timer retry: Timer {
        interval: 300; repeat: true
        onTriggered: {
            if (Remote.connected) {
                // Connected again: stop dialing and wait for state to move.
                t.retry.stop();
                t.back = true;
                return;
            }
            Remote.reconnect();
        }
    }

    property Timer guard: Timer {
        interval: 20000; running: true
        onTriggered: {
            console.error("RUNG5_RECONNECT_FAIL timeout armed=" + t.armed +
                          " dropped=" + t.dropped + " back=" + t.back +
                          " frozen=" + t.frozen + " now=" + t.sys.cpuTemperature);
            Qt.exit(1);
        }
    }
}
