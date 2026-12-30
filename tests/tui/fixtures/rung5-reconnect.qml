// When the device comes back as it was, all goes on (§10.14; for a changed one rung5-guard.qml).
// The runner starts it again on the same port. `connected` is not enough: the values have to
// change again.
//
//   qorejs --remote-state host:port fixtures/rung5-reconnect.qml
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
