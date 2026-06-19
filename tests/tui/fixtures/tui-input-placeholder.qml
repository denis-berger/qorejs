import QtQml 2.15
import Tui 1.0

// Verify empty Input renders placeholder text in inspect().

Screen {
    id: root

    Vbox {
        padding: 2

        Input {
            id: inp
            placeholderText: "enter name"
            Tui.fillWidth: true
            focus: true
        }
    }

    Component.onCompleted: {
        var snap = root.inspect();
        var lines = snap.split("\n");

        if (lines[2].indexOf("enter name") < 0) {
            console.error("FAIL row2: " + JSON.stringify(lines[2]));
            exit(1);
        }
        console.error("INPUT_PLACEHOLDER_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1); } }
}
