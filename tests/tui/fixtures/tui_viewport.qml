import QtQml 2.15
import Tui 1.0

// Verify the Viewport primitive: clipping and scrollY offset.
// The Viewport is 6 cols x 4 rows. Content is 10 rows of "R0".."R9",
// each row on its own line. scrollY = 2, so visible rows are R2–R5.

Screen {
    id: root

    Viewport {
        id: vp
        x: 1; y: 1
        width: 6; height: 4
        contentWidth: 6
        contentHeight: 10
        scrollY: 2

        Vbox {
            Repeater {
                model: 10
                delegate: Label { text: "R" + index; width: 6 }
            }
        }
    }

    // Marker outside the viewport to verify clipping.
    Label { text: "OK"; x: 10; y: 1; width: 2 }

    Timer {
        interval: 120; running: true; repeat: false
        onTriggered: {
            console.error("DBG vp.x=" + vp.x + " y=" + vp.y + " w=" + vp.width + " h=" + vp.height);
            console.error("DBG vp.scrollX=" + vp.scrollX + " scrollY=" + vp.scrollY);
            console.error("DBG vp.contentWidth=" + vp.contentWidth + " contentHeight=" + vp.contentHeight);

            var snap = root.inspect();
            var lines = snap.split("\n");

            function check(cond, msg) {
                if (!cond) {
                    console.error("FAIL: " + msg);
                    console.error("  snap: " + JSON.stringify(snap));
                    exit(1);
                }
            }

            // Row 0 (y=0) — above the viewport, should be blank.
            check(lines[0].indexOf("R") === -1,
                  "row above viewport is blank, got: " + JSON.stringify(lines[0]));

            // Row 1 (y=1) — viewport top, showing R2 (scrollY=2).
            check(lines[1].substring(1, 5).indexOf("R2") >= 0,
                  "viewport row 0 shows R2, got: " + JSON.stringify(lines[1]));

            // Row 2 (y=2) — R3.
            check(lines[2].substring(1, 5).indexOf("R3") >= 0,
                  "viewport row 1 shows R3, got: " + JSON.stringify(lines[2]));

            // Row 4 (y=4) — last viewport row, showing R5.
            check(lines[4].substring(1, 5).indexOf("R5") >= 0,
                  "viewport row 3 shows R5, got: " + JSON.stringify(lines[4]));

            // Row 5 (y=5) — below the viewport, should be blank.
            check(lines.length < 6 || lines[5].substring(1, 5).indexOf("R") === -1,
                  "row below viewport is blank, got: " + JSON.stringify(lines.length > 5 ? lines[5] : ""));

            // R0 and R1 are scrolled away — must not appear.
            check(snap.indexOf("R0") === -1,
                  "R0 (scrolled away) not visible");
            check(snap.indexOf("R1") === -1,
                  "R1 (scrolled away) not visible");

            // Marker outside viewport is visible.
            check(lines[1].indexOf("OK") >= 0,
                  "marker outside viewport is visible");

            console.error("VIEWPORT_OK");
            exit(0);
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
