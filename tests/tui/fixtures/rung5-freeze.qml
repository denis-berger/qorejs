// When the device is gone, its values stay as they were and Remote.connected is false (§10.8). The
// runner kills it.
//
//   qorejs --remote-state host:port rung5-freeze.qml
import QtQml
import Device

QtObject {
    id: t

    property bool armed: false
    property real snap: -1

    property SystemInfo sys: SystemInfo {
        onCpuTemperatureChanged: { if (Remote.connected && cpuTemperature > 0) t.armed = true }
    }

    property var _c: Connections {
        target: Remote
        function onConnectedChanged() {
            if (!Remote.connected && t.armed) { t.snap = t.sys.cpuTemperature; t.verify.start(); }
        }
    }

    property Timer verify: Timer {
        interval: 900
        onTriggered: {
            var ok = !Remote.connected && t.snap > 0 && t.sys.cpuTemperature === t.snap;
            console.error(ok ? "RUNG5_FREEZE_OK"
                             : "RUNG5_FREEZE_FAIL conn=" + Remote.connected + " snap=" + t.snap + " now=" + t.sys.cpuTemperature);
            Qt.exit(ok ? 0 : 1);
        }
    }

    property Timer guard: Timer {
        interval: 12000; running: true
        onTriggered: { console.error("RUNG5_FREEZE_FAIL timeout armed=" + t.armed); Qt.exit(1); }
    }
}
