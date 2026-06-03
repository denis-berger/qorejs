import QtQml 2.15
import Tui 1.0

// Focus cycling between Input and Button via Tab.

Screen {
    id: root
    property string log: ""

    Vbox {
        padding: 2

        Input {
            id: inp
            focus: true
            Tui.fillWidth: true
            onActiveFocusChanged: {
                if (activeFocus) root.log += "I;"
            }
        }

        Button {
            id: btn
            text: "Go"
            focus: true
            onActiveFocusChanged: {
                if (activeFocus) root.log += "B;"
            }
            onClicked: {
                console.error("LOG:" + root.log);
                if (root.log === "I;B;") {
                    console.error("FOCUS_MIXED_OK");
                    exit(0);
                } else {
                    console.error("FAIL log: " + root.log);
                    exit(1);
                }
            }
        }
    }

    Component.onCompleted: console.log("READY")

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
