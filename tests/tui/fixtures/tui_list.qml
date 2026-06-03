import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    List {
        id: lst
        model: ["Alpha", "Beta", "Gamma"]
        currentIndex: 0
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

        check(lines[0].indexOf("> Alpha") === 0, "row0 = '> Alpha', got " + JSON.stringify(lines[0]));
        check(lines[1].indexOf("  Beta") === 0,  "row1 = '  Beta', got " + JSON.stringify(lines[1]));
        check(lines[2].indexOf("  Gamma") === 0, "row2 = '  Gamma', got " + JSON.stringify(lines[2]));

        check(lst.count === 3, "count=3, got " + lst.count);
        check(lst.currentItem === "Alpha", "currentItem=Alpha, got " + lst.currentItem);

        // Move selection and verify after render
        lst.currentIndex = 2;
        setTimeout(function() {
            var snap2 = root.inspect();
            var lines2 = snap2.split("\n");

            function check2(cond, msg) {
                if (!cond) {
                    console.error("FAIL: " + msg);
                    console.error("  snap2: " + JSON.stringify(snap2));
                    exit(1);
                }
            }

            check2(lines2[0].indexOf("  Alpha") === 0, "after move: row0 = '  Alpha', got " + JSON.stringify(lines2[0]));
            check2(lines2[2].indexOf("> Gamma") === 0, "after move: row2 = '> Gamma', got " + JSON.stringify(lines2[2]));
            check2(lst.currentItem === "Gamma", "currentItem=Gamma, got " + lst.currentItem);

            console.error("LIST_OK");
            exit(0);
        }, 50);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1); } }
}
