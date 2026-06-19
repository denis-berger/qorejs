import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    // Test 4: Nested layout — Vbox containing Hbox
    Vbox {
        Hbox {
            Label { text: "R0C0" }
            Label { text: "R0C1" }
        }
        Hbox {
            Label { text: "R1C0" }
            Label { text: "R1C1" }
        }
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

        check(lines[0].indexOf("R0C0") === 0, "row0 starts with R0C0");
        check(lines[0].indexOf("R0C1") === 4, "R0C1 at col 4");
        check(lines[1].indexOf("R1C0") === 0, "row1 starts with R1C0");
        check(lines[1].indexOf("R1C1") === 4, "R1C1 at col 4");

        console.error("NESTED_OK");
        exit(0);
    }
}
