import QtQml 2.15
import Tui 1.0

// Declarative Timer: onTriggered fires, stop() halts, repeat works.
Screen {
    id: root
    property int ticks: 0

    Label { id: counter; text: "0"; Tui.fillWidth: true; Tui.fillHeight: true }

    Timer {
        id: ticker
        interval: 100
        repeat: true
        running: true
        onTriggered: {
            root.ticks++;
        }
    }

    // A second timer to stop the first and verify count
    Timer {
        interval: 350
        repeat: false
        running: true
        onTriggered: {
            ticker.stop();

            function check(cond, msg) {
                if (!cond) {
                    console.error("FAIL: " + msg + " ticks=" + root.ticks);
                    exit(1);
                }
            }

            // At 350ms with 100ms interval, expect 3 ticks (at 100, 200, 300)
            check(root.ticks >= 2 && root.ticks <= 4,
                  "expected 2-4 ticks, got " + root.ticks);

            console.error("TIMER_OK");
            exit(0);
        }
    }
}
