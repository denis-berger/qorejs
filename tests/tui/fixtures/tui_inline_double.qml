import QtQml 2.15
import Tui 1.0

InlineRegion {
    id: first
    regionHeight: 3

    Component.onCompleted: {
        // Creating a Screen while InlineRegion is active must fail.
        var failed = false;
        var c = null;
        try {
            c = Qt.createQmlObject('import Tui 1.0; Screen {}', first);
        } catch (e) {
            failed = true;
        }
        if (!c || failed) {
            // Also try a second InlineRegion.
            var failed2 = false;
            var c2 = null;
            try {
                c2 = Qt.createQmlObject('import Tui 1.0; InlineRegion { regionHeight: 2 }', first);
            } catch (e) {
                failed2 = true;
            }
            if (!c2 || failed2) {
                console.error("INLINE_DOUBLE_OK");
                exit(0);
            } else {
                console.error("FAIL: second InlineRegion was accepted");
                exit(2);
            }
        } else {
            console.error("FAIL: Screen was accepted while InlineRegion active");
            exit(2);
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
