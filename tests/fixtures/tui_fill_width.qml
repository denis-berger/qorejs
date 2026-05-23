import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    // Test 3: fillWidth — label stretches to fill remaining space
    Hbox {
        Label { text: "FIXED" }
        Label { text: "STRETCH"; Tui.fillWidth: true }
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

        // FIXED should be at col 0, STRETCH immediately after it (col 5)
        check(lines[0].indexOf("FIXED") === 0, "row0 starts with FIXED");
        check(lines[0].indexOf("STRETCH") >= 5, "STRETCH appears at or after col 5, at: " + lines[0].indexOf("STRETCH"));

        console.error("FILL_OK");
        exit(0);
    }
}
