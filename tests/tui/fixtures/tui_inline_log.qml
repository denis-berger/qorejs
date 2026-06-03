import QtQml 2.15
import Tui 1.0

InlineRegion {
    id: root
    regionHeight: 3

    property int logCount: 0

    Label { text: "status line" }

    onLogged: function(text) {
        root.logCount++;
    }

    Component.onCompleted: {
        root.log("line one");
        root.log("line two");
        if (root.logCount !== 2) {
            console.error("FAIL: expected 2 logged signals, got " + root.logCount);
            exit(1);
        }
        var snap = root.inspect();
        if (snap.indexOf("status line") < 0) {
            console.error("FAIL: region content lost after log: " + snap);
            exit(1);
        }
        console.error("INLINE_LOG_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
