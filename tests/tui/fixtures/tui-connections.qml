import QtQml 2.15
import Tui 1.0

// Connections: declarative signal handler receives signals from target.
Screen {
    id: root
    property int ticks: 0

    Label { id: lbl; text: "0"; Tui.fillWidth: true; Tui.fillHeight: true }

    Timer {
        id: ticker
        interval: 100
        repeat: true
        running: true
    }

    Connections {
        target: ticker
        function onTriggered() {
            root.ticks++;
            lbl.text = "" + root.ticks;
        }
    }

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

            check(root.ticks >= 2 && root.ticks <= 4,
                  "expected 2-4 ticks, got " + root.ticks);
            check(lbl.text === "" + root.ticks,
                  "label text=" + lbl.text + " ticks=" + root.ticks);

            console.error("CONNECTIONS_OK");
            exit(0);
        }
    }
}
