// A device with nothing to say (test-rung5-silent.sh) is asked, answers, and stays.
import QtQml
import Device

QtObject {
    property Mover m: Mover {}
    property var _c: Connections { target: Remote; function onDisconnected() { console.error("QUIET_DOWN " + Remote.lastError); Qt.exit(1); } }
    property Timer end: Timer { interval: 2000; running: true; onTriggered: Qt.exit(Remote.connected ? 0 : 1) }
    Component.onCompleted: { Remote.idleInterval = 100; Remote.answerTimeout = 200; }
}
