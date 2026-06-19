import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    // Test 2: Vbox — two labels stacked vertically
    Vbox {
        Label { text: "TOP" }
        Label { text: "BOT" }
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

        check(lines[0].indexOf("TOP") === 0, "row0 starts with TOP, got: " + JSON.stringify(lines[0]));
        check(lines[1].indexOf("BOT") === 0, "row1 starts with BOT, got: " + JSON.stringify(lines[1]));

        console.error("VBOX_OK");
        exit(0);
    }
}
