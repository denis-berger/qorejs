import QtQml 2.15
import Tui 1.0

InlineRegion {
    id: root
    regionHeight: 3

    property string result: ""

    Vbox {
        Button {
            id: btn
            text: "Go"
            focus: true
            onClicked: root.result += "B"
        }
        Input {
            id: inp
            focus: true
            onAccepted: root.result += "I"
        }
    }

    Component.onCompleted: {
        // Verify focus is on first focusable item (Button)
        if (!btn.activeFocus) {
            console.error("FAIL: button should have initial focus");
            exit(1);
        }
        console.error("INLINE_FOCUS_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
