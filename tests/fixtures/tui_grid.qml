import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    Grid {
        columns: 3
        Tui.fillWidth: true
        Tui.fillHeight: true

        Label { id: l1; text: "A" }
        Label { id: l2; text: "B" }
        Label { id: l3; text: "C" }
        Label { id: l4; text: "D" }
        Label { id: l5; text: "E" }
    }

    Component.onCompleted: {
        var snap = root.inspect();
        // All labels should be rendered.
        if (snap.indexOf("A") < 0 || snap.indexOf("E") < 0) {
            console.error("FAIL: labels missing: " + snap);
            exit(1);
        }

        // l1 and l2 should be on the same row (row 0).
        if (l1.y !== l2.y) {
            console.error("FAIL: l1.y=" + l1.y + " l2.y=" + l2.y + " should be same row");
            exit(1);
        }
        // l4 should be on a different row than l1 (wrapped).
        if (l4.y === l1.y) {
            console.error("FAIL: l4 should be on second row, y=" + l4.y);
            exit(1);
        }

        console.error("TUI_GRID_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
