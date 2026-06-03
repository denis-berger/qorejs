import QtQml 2.15
import Tui 1.0

// Verify Button renders "[ OK ]" via Screen.inspect().

Screen {
    id: root

    Vbox {
        padding: 2

        Button {
            id: btn
            text: "OK"
            focus: true
        }
    }

    Component.onCompleted: {
        var snap = root.inspect();
        var lines = snap.split("\n");

        // Row 2 (padding=2): "  [ OK ]"
        if (lines[2] !== "  [ OK ]") {
            console.error("FAIL row2: " + JSON.stringify(lines[2]));
            exit(1);
        }
        console.error("BUTTON_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1); } }
}
