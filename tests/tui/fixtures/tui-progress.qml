import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    Progress {
        id: prog
        value: 0.5
        Tui.preferredWidth: 10
        Tui.preferredHeight: 1
    }

    Component.onCompleted: {
        var snap = root.inspect();
        var lines = snap.split("\n");
        var row0 = lines[0];

        function check(cond, msg) {
            if (!cond) {
                console.error("FAIL: " + msg);
                console.error("  snap: " + JSON.stringify(snap));
                exit(1);
            }
        }

        // At value=0.5, width=10: 5 filled + 5 empty chars
        check(row0.length >= 10, "row0 length >= 10, got " + row0.length);

        var filled = 0, empty = 0;
        for (var i = 0; i < 10; i++) {
            if (row0[i] === "█") filled++;
            else if (row0[i] === "░") empty++;
        }
        check(filled === 5, "5 filled chars, got " + filled);
        check(empty === 5, "5 empty chars, got " + empty);

        // Change value and verify after event loop tick
        prog.value = 0.0;
        setTimeout(function() {
            var snap2 = root.inspect();
            var row02 = snap2.split("\n")[0];
            var filled2 = 0;
            for (var j = 0; j < 10; j++) {
                if (row02[j] === "█") filled2++;
            }
            check(filled2 === 0, "value=0: 0 filled, got " + filled2);

            prog.value = 1.0;
            setTimeout(function() {
                var snap3 = root.inspect();
                var row03 = snap3.split("\n")[0];
                var empty3 = 0;
                for (var k = 0; k < 10; k++) {
                    if (row03[k] === "░") empty3++;
                }
                check(empty3 === 0, "value=1: 0 empty, got " + empty3);

                console.error("PROGRESS_OK");
                exit(0);
            }, 50);
        }, 50);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1); } }
}
