import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    Component.onCompleted: console.log("READY")
    property string log: ""

    Vbox {
        Item {
            focus: true
            onKeyPressed: function(key) { root.log += "A:" + key + ";" }
        }
        Item {
            focus: true
            onKeyPressed: function(key) { root.log += "B:" + key + ";" }
        }
    }

    onKeyPressed: function(key) {
        if (key === Key.Enter)
            exit(0)
    }

    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
