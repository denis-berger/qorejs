import QtQml 2.15
import Tui 1.0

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
