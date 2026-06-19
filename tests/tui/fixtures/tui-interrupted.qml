import QtQml 2.15
import Tui 1.0

Screen {
    Component.onCompleted: console.log("READY")

    onInterrupted: exit(0)

    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
