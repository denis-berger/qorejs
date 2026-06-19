import QtQml 2.15
import Tui 1.0

InlineRegion {
    id: root
    regionHeight: 3

    property int logCount: 0

    Label { text: "region" }

    onLogged: function(text) {
        root.logCount++;
    }

    Component.onCompleted: {
        // console.log should be redirected through log() for InlineRegion
        console.log("redirected message");
        if (root.logCount !== 1) {
            console.error("FAIL: console.log not redirected, logCount=" + root.logCount);
            exit(1);
        }
        console.error("INLINE_CONSOLE_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
