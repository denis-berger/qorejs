import QtQml 2.15
import Tui 1.0

InlineRegion {
    id: root
    regionHeight: 3
    clearOnExit: true

    Label { text: "will be cleared" }

    Component.onCompleted: {
        console.error("INLINE_EXIT_CLEAR_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
