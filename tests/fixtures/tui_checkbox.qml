import QtQml 2.15
import Tui 1.0

// Verify Checkbox renders [ ] and [✓] states.

Screen {
    id: root

    Vbox {
        padding: 1

        Checkbox {
            id: cb
            text: "Enable"
            focus: true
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
                // Initial: unchecked
                if (cb.checked) {
                    console.error("FAIL: checked on init");
                    exit(1);
                }
                var snap = root.inspect();
                if (snap.indexOf("[ ] Enable") < 0) {
                    console.error("FAIL: unchecked state: " + snap);
                    exit(1);
                }
                cb.checked = true;

            } else if (step === 2) {
                // After render: checked
                if (!cb.checked) {
                    console.error("FAIL: not checked after set");
                    exit(1);
                }
                var snap2 = root.inspect();
                if (snap2.indexOf("[✓] Enable") < 0) {
                    console.error("FAIL: checked state: " + snap2);
                    exit(1);
                }
                console.error("CHECKBOX_OK");
                exit(0);
            }
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
