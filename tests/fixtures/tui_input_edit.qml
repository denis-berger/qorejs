import QtQml 2.15
import Tui 1.0

// Input editing test: type "abc", Backspace x3, type "xyz", Enter to accept.

Screen {
    id: root

    Vbox {
        padding: 2

        Input {
            id: inp
            focus: true
            Tui.fillWidth: true
            onAccepted: {
                if (inp.text === "xyz") {
                    console.error("INPUT_EDIT_OK");
                    exit(0);
                } else {
                    console.error("FAIL got: " + inp.text);
                    exit(1);
                }
            }
        }
    }

    Component.onCompleted: console.log("READY")

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
