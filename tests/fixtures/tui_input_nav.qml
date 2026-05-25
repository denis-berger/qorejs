import QtQml 2.15
import Tui 1.0

// Input navigation test: type "abc", Home, type "X", End, type "Y", verify "XabcY".

Screen {
    id: root

    Vbox {
        padding: 2

        Input {
            id: inp
            focus: true
            Tui.fillWidth: true
            onAccepted: {
                if (inp.text === "XabcY") {
                    console.error("INPUT_NAV_OK");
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
