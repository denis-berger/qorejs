import QtQml
import Tui

Screen {
    Component.onCompleted: console.log("READY")

    onKeyPressed: function(key, text) {
        if (key === Key.Escape) {
            console.log("GOT_ESCAPE")
            exit(0)
        }
    }

    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
