import QtQml 2.15
import Tui 1.0

// Verify that resetting a Tui.margins binding to 0 actually clears the
// Yoga margin — the fix removed the `> 0` guard so a zero margin is
// always applied to the Yoga node.
Screen {
    id: root
    property real marginValue: 2

    Vbox {
        Tui.fillWidth: true
        Label { text: "A"; height: 1 }
        Label { text: "B"; height: 1; Tui.margins: root.marginValue }
    }

    Component.onCompleted: {
        var snap = root.inspect();
        var lines = snap.split("\n");

        function check(cond, msg) {
            if (!cond) {
                console.error("FAIL: " + msg);
                console.error("  snap: " + JSON.stringify(snap));
                exit(1);
            }
        }

        // With margins=2, Yoga inserts 2 rows before B on all sides:
        // top-margin=2 pushes B down to row 3 (A occupies row 0,
        // bottom-margin of A expands to row 1, top-margin of B fills row 1-2).
        // Actually Yoga applies top margin before the element:
        // A at row 0, 2-row gap (top margin of B), B at row 3.
        check(lines[0] === "A", "A at row 0 initially, got: " + JSON.stringify(lines[0]));
        // B must NOT be at row 1 (that would mean the margin is absent).
        check(lines[1] !== "B", "B is not at row 1 with margins=2");

        // Now clear the margin.
        root.marginValue = 0;

        setTimeout(function() {
            var snap2 = root.inspect();
            var lines2 = snap2.split("\n");

            check(lines2[0] === "A", "A still at row 0 after margin cleared");
            check(lines2[1] === "B",
                  "B moved to row 1 after margin reset to 0, got: " +
                  JSON.stringify(lines2[1]));

            console.error("MARGIN_ZERO_OK");
            exit(0);
        }, 50);
    }
}
