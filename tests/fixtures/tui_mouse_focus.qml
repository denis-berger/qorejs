import QtQml 2.15
import Tui 1.0

// Mouse click on a focusable widget moves focus to it (click-to-focus).

Screen {
    id: root
    mouseMode: Screen.Explicit

    Vbox {
        padding: 1

        Button {
            id: btnA
            text: "A"
            focus: true
            mouseEnabled: true
        }

        Button {
            id: btnB
            text: "B"
            focus: true
            mouseEnabled: true
            onActiveFocusChanged: {
                if (btnB.activeFocus) {
                    console.error("FOCUS_OK");
                    exit(0);
                }
            }
        }
    }

    Component.onCompleted: console.log("READY")

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
