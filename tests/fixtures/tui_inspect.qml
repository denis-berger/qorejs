import QtQml 2.15
import Tui 1.0

// Verify rendering via Screen.inspect() — no ANSI parsing needed.
// Output goes to stderr (via console.error) so the alt-screen frame
// is not corrupted; the PTY harness reads it back.
Screen {
    id: root
    property string greeting: "HELLO"

    Label { text: "STATIC"; x: 0; y: 0; width: 6; height: 1 }
    Label { text: root.greeting; x: 0; y: 1; width: 10; height: 1 }
    Label { text: "ROW2"; x: 4; y: 2; width: 4; height: 1 }

    Component.onCompleted: {
        // Check initial render.
        var snap = root.inspect();
        var lines = snap.split("\n");
        if (lines[0] !== "STATIC") {
            console.error("FAIL row0: " + JSON.stringify(lines[0]));
            exit(1);
        }
        if (lines[1] !== "HELLO") {
            console.error("FAIL row1: " + JSON.stringify(lines[1]));
            exit(1);
        }
        // Row 2 has ROW2 starting at column 4, so "    ROW2"
        if (lines[2] !== "    ROW2") {
            console.error("FAIL row2: " + JSON.stringify(lines[2]));
            exit(1);
        }

        // Change binding, wait for re-render, verify.
        root.greeting = "WORLD";
        setTimeout(function() {
            var snap2 = root.inspect();
            var lines2 = snap2.split("\n");
            if (lines2[1] !== "WORLD") {
                console.error("FAIL row1 after update: " + JSON.stringify(lines2[1]));
                exit(1);
            }
            // STATIC and ROW2 unchanged.
            if (lines2[0] !== "STATIC") {
                console.error("FAIL row0 after update: " + JSON.stringify(lines2[0]));
                exit(1);
            }
            if (lines2[2] !== "    ROW2") {
                console.error("FAIL row2 after update: " + JSON.stringify(lines2[2]));
                exit(1);
            }
            console.error("INSPECT_OK");
            exit(0);
        }, 50);
    }
}
