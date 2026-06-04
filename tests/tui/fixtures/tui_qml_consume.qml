import QtQml 2.15
import Tui 1.0 as T
import TuiQml 1.0

// Parity: a focused Button must CONSUME Enter (acceptKey), so it does not
// bubble to the enclosing container — same as the C++ Button (keyEvent->true).
T.Screen {
    id: root
    property string log: ""
    Component.onCompleted: console.log("READY")

    Vbox {
        // Must NOT fire for Enter if the Button consumed it.
        onKeyPressed: function(key, text) { if (key === Key.Enter) root.log += "VBOX;"; }
        Button {
            text: "OK"
            focus: true
            onClicked: root.log += "CLICK;"
        }
    }

    onKeyPressed: function(key, text) {
        if (text === "q") { console.log("LOG:" + root.log); exit(0); }
    }
    Timer { interval: 5000; running: true; onTriggered: { console.log("LOG:" + root.log); exit(1); } }
}
