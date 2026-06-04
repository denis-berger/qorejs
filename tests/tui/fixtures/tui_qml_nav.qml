import QtQml 2.15
import Tui 1.0 as T
import TuiQml 1.0

// Verify Tab and arrow navigation move focus across pure-QML Buttons.
T.Screen {
    id: root
    property string log: ""
    Component.onCompleted: console.log("READY")

    Hbox {
        spacing: 1
        Button { text: "A"; focus: true
            onActiveFocusChanged: root.log += "A:" + (activeFocus ? "1" : "0") + ";" }
        Button { text: "B"; focus: true
            onActiveFocusChanged: root.log += "B:" + (activeFocus ? "1" : "0") + ";" }
        Button { text: "C"; focus: true
            onActiveFocusChanged: root.log += "C:" + (activeFocus ? "1" : "0") + ";" }
    }

    onKeyPressed: function(key, text) {
        if (key === Key.Enter) { console.log("LOG:" + root.log); exit(0); }
    }

    Timer { interval: 5000; running: true; onTriggered: { console.log("LOG:" + root.log); exit(1); } }
}
