import QtQml 2.15
import Tui 1.0

InlineRegion {
    id: root
    regionHeight: 3

    Label { text: "hello inline" }

    Component.onCompleted: {
        var snap = root.inspect();
        if (snap.indexOf("hello inline") < 0) {
            console.error("FAIL: label not found in inspect: " + snap);
            exit(1);
        }
        console.error("INLINE_BASIC_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
