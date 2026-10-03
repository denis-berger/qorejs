import QtQml
import Tui

// Label.spans under wrap: true — span offsets index the whole text and are
// rebased onto each wrapped line. Each case gets its own color so the pty
// output can be grepped as "<color>m<expected run>".
//  w1: "aaa bbb ccc" @7 → "aaa bbb" / "ccc"; span "bb c" (5,4) crosses the
//      break: red "bb" ends line 1, red "c" starts line 2 (break space unstyled).
//  w2: "xx\nyy  zz" @10 → "xx" / "yy  zz"; span "zz" (7,2) sits after a '\n'
//      and a double space (kept inside a line) — blue.
//  w3: "abcdefghij" @4 → hard break "abcd" / "efgh" / "ij"; span "fg" (5,2)
//      lands mid-chunk on line 2 — magenta.

Screen {
    id: root

    Vbox {
        padding: 0
        Label {
            id: w1
            width: 7; wrap: true
            text: "aaa bbb ccc"
            spans: [ { start: 5, length: 4, fg: 0xFF0000 } ]
        }
        Label {
            id: w2
            width: 10; wrap: true
            text: "xx\nyy  zz"
            spans: [ { start: 7, length: 2, fg: 0x0000FF } ]
        }
        Label {
            id: w3
            width: 4; wrap: true
            text: "abcdefghij"
            spans: [ { start: 5, length: 2, fg: 0xFF00FF } ]
        }
    }

    Timer {
        interval: 300; running: true
        onTriggered: {
            var snap = root.inspect();
            var want = ["aaa bbb", "ccc", "xx", "yy  zz", "abcd", "efgh", "ij"];
            for (var i = 0; i < want.length; ++i)
                if (snap.indexOf(want[i]) < 0) {
                    console.error("FAIL: missing line '" + want[i] + "' in: " + snap);
                    Qt.exit(1);
                    return;
                }
            if (w1.lineCount !== 2 || w2.lineCount !== 2 || w3.lineCount !== 3) {
                console.error("FAIL: lineCounts " + w1.lineCount + "," + w2.lineCount + "," + w3.lineCount);
                Qt.exit(1);
                return;
            }
            console.error("STYLED_WRAP_OK");
            Qt.exit(0);
        }
    }
}
