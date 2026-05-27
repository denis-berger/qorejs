import QtQml 2.15
import Tui 1.0

InlineRegion {
    id: root
    regionHeight: 4

    property int logCount: 0

    Label { text: "status" }

    onLogged: function(text) {
        root.logCount++;
    }

    Component.onCompleted: {
        // Multi-line log: two lines in one call
        root.log("first\nsecond");
        if (root.logCount !== 1) {
            console.error("FAIL: expected 1 logged signal, got " + root.logCount);
            exit(1);
        }
        // Region should still have its content intact
        var snap = root.inspect();
        if (snap.indexOf("status") < 0) {
            console.error("FAIL: region lost after multiline log: " + snap);
            exit(1);
        }
        // Single-line log still works after
        root.log("third");
        if (root.logCount !== 2) {
            console.error("FAIL: expected 2 logged signals, got " + root.logCount);
            exit(1);
        }
        console.error("INLINE_MULTILINE_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
