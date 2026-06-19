import QtQml 2.15
import Tui 1.0

// Verify flexGrow: 2 vs 1 gives a 2:1 width ratio in an Hbox.

Screen {
    id: root
    width: 30
    height: 3

    Hbox {
        Label {
            id: a
            text: "A"
            Tui.flexGrow: 2
        }
        Label {
            id: b
            text: "B"
            Tui.flexGrow: 1
        }
    }

    Component.onCompleted: {
        var aw = a.width;
        var bw = b.width;
        if (aw > bw && aw >= 18 && bw >= 9) {
            console.error("FLEX_GROW_OK a=" + aw + " b=" + bw);
            exit(0);
        } else {
            console.error("FAIL a.width=" + aw + " b.width=" + bw);
            exit(1);
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1); } }
}
