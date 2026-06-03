import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    Canvas {
        id: cv
        width: 20
        height: 5

        Label { text: "child" }
    }

    Component.onCompleted: {
        cv.drawText(0, 2, "drawn");
    }

    // Wait for render after drawText.
    Timer {
        id: checkDraw
        interval: 50; running: true; repeat: false
        onTriggered: {
            var snap = root.inspect();

            if (snap.indexOf("child") < 0) {
                console.error("FAIL: child label missing: " + snap);
                exit(1);
            }
            if (snap.indexOf("drawn") < 0) {
                console.error("FAIL: drawText missing: " + snap);
                exit(1);
            }

            // Clear should wipe programmatic content.
            cv.clear();
            checkClear.running = true;
        }
    }

    Timer {
        id: checkClear
        interval: 50; running: false; repeat: false
        onTriggered: {
            var snap = root.inspect();
            if (snap.indexOf("child") < 0) {
                console.error("FAIL: child lost after clear: " + snap);
                exit(1);
            }

            console.error("TUI_CANVAS_OK");
            exit(0);
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
