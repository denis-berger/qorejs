import QtQml 2.15
import Tui 1.0

// Verify border drawing on a Vbox with title.

Screen {
    id: root

    Vbox {
        padding: 1

        Vbox {
            id: bordered
            border: true
            borderTitle: "Test"
            padding: 1
            Tui.fillWidth: true

            Label { text: "hello" }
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
                var snap = root.inspect();

                // Top border with title "Test"
                if (snap.indexOf("┌") < 0) {
                    console.error("FAIL: no top-left corner: " + snap);
                    exit(1);
                }
                if (snap.indexOf("Test") < 0) {
                    console.error("FAIL: no title: " + snap);
                    exit(1);
                }
                if (snap.indexOf("┐") < 0) {
                    console.error("FAIL: no top-right corner: " + snap);
                    exit(1);
                }

                // "hello" inside
                if (snap.indexOf("hello") < 0) {
                    console.error("FAIL: hello missing: " + snap);
                    exit(1);
                }

                // Bottom border
                if (snap.indexOf("└") < 0) {
                    console.error("FAIL: no bottom-left corner: " + snap);
                    exit(1);
                }

                console.error("BORDER_OK");
                exit(0);
            }
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
