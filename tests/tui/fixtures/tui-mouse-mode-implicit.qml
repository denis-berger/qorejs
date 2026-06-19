import QtQml 2.15
import Tui 1.0

// Implicit mode: a Button with NO mouseEnabled still receives the click,
// because mouseMode: Implicit makes "inherit" items participate by default.

Screen {
    id: root
    mouseMode: Screen.Implicit

    Vbox {
        padding: 2

        Button {
            id: btn
            text: "Click"
            focus: true
            // NOTE: no mouseEnabled here — relies on implicit mode.
            onClicked: {
                console.error("IMPLICIT_CLICKED");
                exit(0);
            }
        }
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
