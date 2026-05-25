import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    Component.onCompleted: console.log("READY")
    property string log: ""

    Vbox {
        Item {
            id: a
            focus: true
            onActiveFocusChanged: root.log += "A:" + (activeFocus ? "1" : "0") + ";"
        }
        Item {
            id: b
            focus: true
            onActiveFocusChanged: root.log += "B:" + (activeFocus ? "1" : "0") + ";"
        }
        Item {
            id: c
            focus: true
            onActiveFocusChanged: root.log += "C:" + (activeFocus ? "1" : "0") + ";"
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
