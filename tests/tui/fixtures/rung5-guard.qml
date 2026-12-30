// When the device comes back with another interface, connecting fails, and the values stay (§10.14).
// The runner replaces it.
//
//   qorejs --remote-state host:port rung5-guard.qml
import QtQml
import Device

QtObject {
    id: t

    property bool armed: false
    property real snap: -1
    property bool tripped: false

    property SystemInfo sys: SystemInfo {
        onCpuTemperatureChanged: { if (Remote.connected && cpuTemperature > 0) t.armed = true }
    }

    property var _c: Connections {
        target: Remote
        function onDisconnected() {
            if (!t.armed || t.tripped) return;
            t.snap = t.sys.cpuTemperature;
            t.retry.start();                 // the v2 server may not be up yet
        }
        function onInterfaceChanged() {
            t.tripped = true;
            t.retry.stop();
            var ok = !Remote.connected && t.snap > 0 && t.sys.cpuTemperature === t.snap;
            console.error(ok ? "RUNG5_GUARD_OK"
                             : "RUNG5_GUARD_FAIL conn=" + Remote.connected +
                               " snap=" + t.snap + " now=" + t.sys.cpuTemperature);
            Qt.exit(ok ? 0 : 1);
        }
    }

    property Timer retry: Timer {
        interval: 300; repeat: true
        onTriggered: Remote.reconnect()
    }

    property Timer guard: Timer {
        interval: 15000; running: true
        onTriggered: {
            console.error("RUNG5_GUARD_FAIL timeout armed=" + t.armed + " tripped=" + t.tripped);
            Qt.exit(1);
        }
    }
}
