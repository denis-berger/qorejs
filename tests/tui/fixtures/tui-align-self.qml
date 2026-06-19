import QtQml
import Tui

// Verify Tui.alignSelf: Tui.AlignCenter centers a label within a Vbox.

Screen {
    id: root
    width: 20
    height: 5

    Vbox {
        Label {
            id: lbl
            text: "hi"
            Tui.alignSelf: Tui.AlignCenter
        }
    }

    Component.onCompleted: {
        var snap = root.inspect();
        var lines = snap.split("\n");
        var row = lines[0];
        var idx = row.indexOf("hi");
        if (idx > 0) {
            console.error("ALIGN_SELF_OK idx=" + idx);
            exit(0);
        } else {
            console.error("FAIL row0: " + JSON.stringify(row));
            exit(1);
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1); } }
}
