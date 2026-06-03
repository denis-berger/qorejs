import QtQml 2.15
import Tui 1.0

// Mouse wheel reaches Screen.onWheel when no descendant consumes it.

Screen {
    id: root
    mouseMode: Screen.Explicit
    mouseEnabled: true

    property int scrollDownCount: 0

    Vbox {
        padding: 2
        Label { text: "Scroll test"; fg: 0x00CC00 }
        Label { text: "" }
        Label { text: "scrolls: " + root.scrollDownCount }
    }

    onWheel: function(ev) {
        if (ev.wheelDelta < 0) {
            root.scrollDownCount++;
            if (root.scrollDownCount >= 1) {
                exit(0);
            }
        }
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
