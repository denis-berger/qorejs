import QtQml
import Tui

Screen {
    id: root
    Component.onCompleted: console.log("READY")
    property string log: ""

    Vbox {
        Item {
            focus: true
            onKeyPressed: function(key, text) { root.log += "A:" + key + ";" }
        }
        Item {
            focus: true
            onKeyPressed: function(key, text) { root.log += "B:" + key + ";" }
        }
    }

    onKeyPressed: function(key, text) {
        if (key === Key.Enter) {
            console.log("LOG:" + root.log)
            exit(0)
        }
    }

    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
