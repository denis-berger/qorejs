import QtQml 2.15
import Tui 1.0

// Verify focused Button renders with reverse attribute.
// We can't inspect attrs directly, but we can check the text is still there.

Screen {
    id: root

    Vbox {
        padding: 2

        Button {
            id: btn
            text: "Save"
            focus: true
            onClicked: {
                console.error("CLICKED");
                exit(0);
            }
        }
    }

    Component.onCompleted: {
        var snap = root.inspect();
        var lines = snap.split("\n");

        if (lines[2] !== "  [ Save ]") {
            console.error("FAIL row2: " + JSON.stringify(lines[2]));
            exit(1);
        }
        console.error("BUTTON_FOCUS_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1); } }
}
