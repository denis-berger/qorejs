import QtQml 2.15
import Tui 1.0

// Verify border drawing without a title.

Screen {
    id: root

    Vbox {
        padding: 1

        Vbox {
            id: bordered
            border: true
            padding: 1
            Tui.fillWidth: true

            Label { text: "plain" }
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
                if (snap.indexOf("┌") < 0) {
                    console.error("FAIL: no top-left corner");
                    exit(1);
                }
                if (snap.indexOf("┐") < 0) {
                    console.error("FAIL: no top-right corner");
                    exit(1);
                }
                if (snap.indexOf("plain") < 0) {
                    console.error("FAIL: content missing");
                    exit(1);
                }
                // Should have all ─ on top edge (no title text)
                if (snap.indexOf("─") < 0) {
                    console.error("FAIL: no horizontal chars");
                    exit(1);
                }
                console.error("BORDER_NOTITLE_OK");
                exit(0);
            }
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
