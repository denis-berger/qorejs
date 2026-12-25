// Client document for test-rung5-evil.sh.
import QtQml
import Device

QtObject {
    id: t
    property Dev d: Dev {}
    property Timer done: Timer {
        interval: 300; running: true
        onTriggered: {
            console.log("app: temp=" + t.d.temp + " polluted=" + ({}).polluted);
            Qt.exit(0);
        }
    }
}
