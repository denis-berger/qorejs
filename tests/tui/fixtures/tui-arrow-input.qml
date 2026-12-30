import QtQml
import Tui

// An Input keeps the arrow keys for its cursor, Tab leaves it. Right, Tab, Enter: I;B;

Screen {
    id: root
    property string log: ""

    Hbox {
        Input  { id: inp; text: "hi"; focus: true; Tui.fillWidth: true
                 onActiveFocusChanged: if (activeFocus) root.log += "I;" }
        Button { id: btn; text: "Go"; focus: true
                 onActiveFocusChanged: if (activeFocus) root.log += "B;"
                 onClicked: {
                     console.log("LOG:" + root.log)
                     if (root.log === "I;B;") {
                         console.log("ARROW_INPUT_OK")
                         exit(0)
                     } else {
                         console.log("FAIL: " + root.log)
                         exit(1)
                     }
                 } }
    }

    Component.onCompleted: console.log("READY")

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.log("FAIL: timeout"); exit(1) } }
}
