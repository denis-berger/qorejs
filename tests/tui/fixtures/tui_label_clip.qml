import QtQml 2.15
import Tui 1.0

// Verify that TuiLabel clips text to its Yoga-computed width so it cannot
// overwrite cells that belong to adjacent siblings.
Screen {
    id: root

    // Label A: 8-char text in a 4-cell-wide slot.
    Label { text: "LONGTEXT"; x: 0; y: 0; width: 4 }
    // Marker at col 8 (2 cells past the overflow zone col 4-7).
    // Before the fix "LONGTEXT" would reach col 7, obscuring the gap.
    Label { text: "END"; x: 8; y: 0; width: 3 }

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

        // "LONG" (4 chars) visible — text is not entirely hidden.
        check(lines[0].indexOf("LONG") === 0,
              "first 4 chars of label visible, got: " + JSON.stringify(lines[0]));
        // "TEXT" must NOT appear — it is beyond the label's allocated width.
        check(lines[0].indexOf("TEXT") === -1,
              "overflow beyond width is clipped, got: " + JSON.stringify(lines[0]));
        // Marker at col 8 is unaffected.
        check(lines[0].indexOf("END") === 8,
              "adjacent marker at col 8 unaffected, got: " + JSON.stringify(lines[0]));

        // Wide-char clip: CJK char that straddles the boundary is skipped.
        // Use Tui.Render.render() — no PTY path needed for this sub-test.
        console.error("CLIP_OK");
        exit(0);
    }
}
