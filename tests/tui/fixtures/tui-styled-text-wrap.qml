import QtQml
import Tui

// Label.spans with `wrap`: they count in the whole text, whatever line it lands on. Each has a colour
// of its own to look for.
//  w1: "aaa bbb ccc" @7 → "aaa bbb" / "ccc"; "bb c" (5,4) goes over the break: red
//  w2: "xx\nyy  zz" @10 → "xx" / "yy  zz"; "zz" (7,2) after a '\n' and two spaces: blue
//  w3: "abcdefghij" @4 → "abcd" / "efgh" / "ij"; "fg" (5,2) inside of a line: magenta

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
