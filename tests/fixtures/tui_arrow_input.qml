import QtQml 2.15
import Tui 1.0

// An Input that consumes arrow keys must NOT lose focus to directional
// navigation; Tab still moves focus to the Button.
//
// Drive: Right (cursor move, focus stays on Input), Tab (-> Button), Enter.
// Expected focus-gain log: I;B;  (a stray B from arrow would give I;B;... wrong)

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
