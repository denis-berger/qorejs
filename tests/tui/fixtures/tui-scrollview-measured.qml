import QtQml
import Tui

// Without a contentHeight it is measured: 40 Labels are 40 rows, and with 8 on the screen it
// scrolls by up to 32.

Screen {
    id: root

    Vbox {
        id: box
        height: 8

        ScrollView {
            id: sv
            Tui.fillWidth: true
            Tui.fillHeight: true
            // No contentHeight — extent comes from the measured content layout.

            Vbox {
                Repeater {
                    model: 40
                    delegate: Label { text: "item " + index; Tui.fillWidth: true }
                }
            }
        }
    }

    Timer {
        interval: 120; running: true; repeat: false
        onTriggered: {
            if (sv.height !== 8) {
                console.error("FAIL: viewport height=" + sv.height + " expected 8");
                exit(1); return;
            }
            sv.scrollY = 1000;
            if (sv.scrollY !== 40 - 8) {
                console.error("FAIL: measured scrollY=" + sv.scrollY + " expected 32");
                exit(1); return;
            }
            console.error("TUI_SCROLLVIEW_MEASURED_OK");
            exit(0);
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
