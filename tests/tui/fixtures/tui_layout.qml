import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    // Test 1: Hbox — two labels side by side
    Hbox {
        Label { text: "AAA" }
        Label { text: "BBB" }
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

        // Hbox: AAA and BBB should be side-by-side on row 0
        check(lines[0].indexOf("AAA") === 0, "row0 starts with AAA, got: " + JSON.stringify(lines[0]));
        check(lines[0].indexOf("BBB") === 3, "BBB starts at col 3, got: " + JSON.stringify(lines[0]));

        console.error("LAYOUT_OK");
        exit(0);
    }
}
