import QtQml 2.15
import Tui 1.0

// Mouse click on a Button triggers clicked().

Screen {
    id: root
    mouseMode: Screen.Explicit

    Vbox {
        padding: 2

        Button {
            id: btn
            text: "Click"
            mouseEnabled: true
            focus: true
            onClicked: {
                console.error("MOUSE_CLICKED");
                exit(0);
            }
        }
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
