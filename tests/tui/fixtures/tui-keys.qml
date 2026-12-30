import QtQml
import Tui

Screen {
    Component.onCompleted: console.log("READY")

    onKeyPressed: function(key, text) {
        console.log("KEY:" + key + ":" + text + ":" + lastModifiers)
        if (key === Key.Enter)
            exit(0)
    }

    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
