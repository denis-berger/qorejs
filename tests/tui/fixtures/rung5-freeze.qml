// #8 freeze-on-disconnect: after the device link drops, proxy properties hold
// their last streamed value and Device.Remote.connected goes false (§10.8 — the
// bindings must never break). Arms once real data has streamed while connected;
// when the link drops, snapshots cpuTemperature and asserts it is unchanged a
// beat later. The runner kills the server to trigger the drop.
//
//   QML_IMPORT_PATH=examples/device/proxy qorejs rung5-freeze.qml host:port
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
