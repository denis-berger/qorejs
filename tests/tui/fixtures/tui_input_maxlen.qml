import QtQml 2.15
import Tui 1.0

// Input maximumLength test: limit to 3, type "abcd", verify only "abc".

Screen {
    id: root

    Vbox {
        padding: 2

        Input {
            id: inp
            focus: true
            maximumLength: 3
            Tui.fillWidth: true
            onAccepted: {
                if (inp.text === "abc") {
                    console.error("INPUT_MAXLEN_OK");
                    exit(0);
                } else {
                    console.error("FAIL got: " + JSON.stringify(inp.text));
                    exit(1);
                }
            }
        }
    }

    Component.onCompleted: console.log("READY")

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
