import QtQml
import Tui

Screen {
    Component.onCompleted: console.log("READY")

    onKeyPressed: function(key, text) {
        console.log("KEY:" + key + ":" + text + ":" + lastModifiers)
        // 'q' = 0x71 = 113
        if (key === 113)
            exit(0)
    }

    Timer { interval: 3000; running: true; onTriggered: exit(1) }
}
