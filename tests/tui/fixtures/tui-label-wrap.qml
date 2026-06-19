import QtQml
import Tui

// Verify Label word-wrap: `wrap` splits text to the laid-out width and
// reports lineCount; `wrap:false` stays single-line.

Screen {
    id: root

    Vbox {
        padding: 0

        Label {
            id: nowrap
            text: "the quick brown fox"
            width: 12
        }
        Label {
            id: wrapped
            text: "the quick brown fox"
            width: 12
            wrap: true
        }
    }

    Timer {
        interval: 50
        repeat: true
        running: true
        property int step: 0
        onTriggered: {
            step++;
            if (step === 1) {
                if (nowrap.lineCount !== 1) {
                    console.error("FAIL: nowrap lineCount=" + nowrap.lineCount);
                    Qt.exit(1);
                }
                if (wrapped.lineCount !== 2) {
                    console.error("FAIL: wrapped lineCount=" + wrapped.lineCount);
                    Qt.exit(1);
                }
                var snap = root.inspect();
                if (snap.indexOf("the quick") < 0 || snap.indexOf("brown fox") < 0) {
                    console.error("FAIL: wrapped content: " + snap);
                    Qt.exit(1);
                }
                console.error("LABEL_WRAP_OK");
                Qt.exit(0);
            }
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); Qt.exit(1) } }
}
