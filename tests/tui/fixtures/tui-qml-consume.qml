import QtQml
import Tui

// A focused C++ Button must CONSUME Enter (acceptKey), so it does not bubble
// to the enclosing container (C++ Button keyEvent returns true for Enter).
Screen {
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
