// A device that stops answering without closing anything (test-rung5-silent.sh
// freezes it): the link must go down by itself, and come back.
import QtQml
import Device

QtObject {
    id: t
    property string seen: ""
    property SystemInfo sys: SystemInfo {
        onCpuTemperatureChanged: if (t.seen === "" && Remote.connected) { t.seen = "up"; console.error("SILENT_ARMED"); }
    }
    property var _c: Connections {
        target: Remote
        function onDisconnected() { console.error("SILENT_DOWN " + Remote.state + " (" + Remote.lastError + ")"); t.seen = "down"; }
        function onConnectedChanged() {
            if (!Remote.connected || t.seen !== "down") return;
            console.error("SILENT_BACK");
            Qt.exit(0);
        }
    }
    property Timer guard: Timer { interval: 20000; running: true; onTriggered: { console.error("SILENT_FAIL " + t.seen + " " + Remote.state); Qt.exit(1); } }
    Component.onCompleted: { Remote.autoReconnect = true; Remote.idleInterval = 300; Remote.answerTimeout = 700; }
}
