import QtQml 2.15
import Tui 1.0

// mouseMode: None (the default) must NOT emit SGR mouse-tracking enable
// sequences — apps that don't use the mouse never grab it.

Screen {
    id: root
    // mouseMode defaults to None; assert it explicitly for clarity.
    Component.onCompleted: {
        if (root.mouseMode !== Screen.None) {
            console.error("FAIL: default mouseMode not None");
            exit(1);
        }
        console.log("NONE_READY");
    }
    onInterrupted: exit(0)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
