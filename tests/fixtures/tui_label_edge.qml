import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    // 1. Visibility: hidden label should not render
    Label { id: hidden; text: "GHOST"; x: 0; y: 0; visible: false }
    Label { id: marker; text: "VISIBLE"; x: 0; y: 0 }

    // 2. Overlap: last child wins at same position
    Label { text: "AAAA"; x: 0; y: 1 }
    Label { text: "BB"; x: 0; y: 1 }

    // 3. Out-of-bounds: x=9999 — should not crash, other labels unaffected
    Label { text: "OFFSCREEN"; x: 9999; y: 0 }

    // 4. Empty text: should be harmless
    Label { text: ""; x: 0; y: 2 }
    Label { text: "AFTER_EMPTY"; x: 0; y: 2 }

    // 5. Unicode / wide chars (CJK)
    Label { text: "日本"; x: 0; y: 3 }

    // 6. Nested Item containing a Label (tests recursive paint)
    Item {
        Label { text: "NESTED"; x: 0; y: 4 }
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

        // 1. Hidden label: row 0 should show VISIBLE, not GHOST
        check(lines[0].indexOf("VISIBLE") === 0, "row0 should be VISIBLE, got: " + JSON.stringify(lines[0]));
        check(lines[0].indexOf("GHOST") === -1, "row0 should not contain GHOST");

        // 2. Overlap: BB overwrites first two chars of AAAA → "BBAA"
        check(lines[1].indexOf("BB") === 0, "row1 overlap should start with BB, got: " + JSON.stringify(lines[1]));
        check(lines[1] === "BBAA", "row1 overlap should be BBAA, got: " + JSON.stringify(lines[1]));

        // 3. Out-of-bounds: no crash is the test; row 0 still has VISIBLE
        check(lines[0].indexOf("VISIBLE") === 0, "row0 still VISIBLE after OOB label");

        // 4. Empty text label followed by real label
        check(lines[2] === "AFTER_EMPTY", "row2 should be AFTER_EMPTY, got: " + JSON.stringify(lines[2]));

        // 5. Wide chars: 日本 = 2 codepoints, each 2 cells wide
        check(lines[3].indexOf("日本") === 0, "row3 should start with 日本, got: " + JSON.stringify(lines[3]));

        // 6. Nested label rendered via recursive paint
        check(lines[4] === "NESTED", "row4 should be NESTED, got: " + JSON.stringify(lines[4]));

        // Now test visibility toggle: show the hidden label, hide the visible one
        hidden.visible = true;
        marker.visible = false;
        setTimeout(function() {
            var snap2 = root.inspect();
            var lines2 = snap2.split("\n");
            check(lines2[0].indexOf("GHOST") === 0, "row0 after toggle should show GHOST, got: " + JSON.stringify(lines2[0]));
            check(lines2[0].indexOf("VISIBLE") === -1, "row0 after toggle should not show VISIBLE");

            console.error("EDGE_OK");
            exit(0);
        }, 50);
    }
}
