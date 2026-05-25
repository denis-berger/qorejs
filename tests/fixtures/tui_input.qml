import QtQml 2.15
import Tui 1.0

// Verify Input renders initial text and cursor position.

Screen {
    id: root

    Vbox {
        padding: 2

        Input {
            id: inp
            text: "hello"
            Tui.fillWidth: true
            focus: true
        }
    }

    Component.onCompleted: {
        var snap = root.inspect();
        var lines = snap.split("\n");

        // Row 2 should contain "hello" — the cursor (reverse) won't show in inspect().
        if (lines[2].indexOf("hello") < 0) {
            console.error("FAIL row2: " + JSON.stringify(lines[2]));
            exit(1);
        }
        console.error("INPUT_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1); } }
}
