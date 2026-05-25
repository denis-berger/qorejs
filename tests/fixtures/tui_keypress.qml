import QtQml 2.15
import Tui 1.0

Screen {
    Component.onCompleted: console.log("READY")

    onKeyPressed: function(key, text) {
        // 'q' = 0x71 = 113
        if (key === 113)
            exit(0)
    }

    Timer { interval: 3000; running: true; onTriggered: exit(1) }
}
