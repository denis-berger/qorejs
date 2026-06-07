import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    // Constrained-width container forces wrapping: 5 labels × 4 chars = 20 cols
    // but the container is only 12 wide, so items must wrap to a second row.
    Item {
        id: wrap
        width: 12
        Tui.fillHeight: true
        flexDirection: "row"
        flexWrap: true

        Label { id: l1; text: "AAAA" }
        Label { id: l2; text: "BBBB" }
        Label { id: l3; text: "CCCC" }
        Label { id: l4; text: "DDDD" }
        Label { id: l5; text: "EEEE" }
    }

    Component.onCompleted: {
        // All labels should be rendered.
        var snap = root.inspect();
        if (snap.indexOf("A") < 0 || snap.indexOf("E") < 0) {
            console.error("FAIL: labels missing: " + snap);
            exit(1);
        }

        // l1 and l2 should be on the same row (flex-direction: row, both fit
        // in 12 cols: 4 + 4 = 8 ≤ 12).
        if (l1.y !== l2.y) {
            console.error("FAIL: l1.y=" + l1.y + " l2.y=" + l2.y + " should be same row");
            exit(1);
        }

        // l4 should wrap to a different row than l1 (3 × 4 = 12, so l4 is the
        // first item that overflows).  With YGWrapNoWrap this would stay on
        // row 0 — only YGWrapWrap pushes it to a new row.
        if (l4.y === l1.y) {
            console.error("FAIL: l4.y=" + l4.y + " should differ from l1.y=" + l1.y + " (wrap)");
            exit(1);
        }

        console.error("TUI_FLEXWRAP_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
