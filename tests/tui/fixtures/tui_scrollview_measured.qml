import QtQml 2.15
import Tui 1.0

// Regression: a ScrollView with NO contentHeight must derive its scrollable
// extent from the content's natural (measured) height, laid out in the private
// content pass — not from the viewport. Here 40 stacked 1-row Labels measure to
// 40 rows; the viewport is the fixed 8-row box, so max scroll == 32.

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
