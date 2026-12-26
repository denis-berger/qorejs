import QtQml
import Tui

Screen {
    id: root
    Component.onCompleted: console.log("READY")

    Vbox {
        onKeyPressed: function(key, text) {
            if (key === Key.Enter)
                exit(0)
        }

        Item {
            focus: true
        }
    }

    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
