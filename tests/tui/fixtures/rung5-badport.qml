// #10 unreachable device: pointed at a dead port, the client must not crash —
// Remote.connected simply stays false (ws error -> console.warn in Remote.qml).
//
//   QML_IMPORT_PATH=examples/device/proxy qorejs rung5-badport.qml host:deadport
import QtQml
import Device

QtObject {
    id: t
    property SystemInfo sys: SystemInfo {}   // triggers Remote's connect attempt

    property Timer done: Timer {
        interval: 2000; running: true
        onTriggered: {
            var ok = !Remote.connected;
            console.error(ok ? "RUNG5_BADPORT_OK" : "RUNG5_BADPORT_FAIL unexpectedly connected");
            Qt.exit(ok ? 0 : 1);
        }
    }
}
