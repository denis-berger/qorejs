import QtQml
import Tui

// A border takes a row above and below: 10 rows show 8, and 40 rows scroll by up to 32.

Screen {
    id: root

    Vbox {
        ScrollView {
            id: sv
            border: true
            width: 20
            height: 10
            contentHeight: 40

            Vbox {
                Repeater {
                    model: 40
                    delegate: Label { text: "n " + index; Tui.fillWidth: true }
                }
            }
        }
    }

    Timer {
        interval: 120; running: true; repeat: false
        onTriggered: {
            sv.scrollY = 1000;
            if (sv.scrollY !== 40 - (10 - 2)) {
                console.error("FAIL: bordered scrollY=" + sv.scrollY + " expected 32");
                exit(1); return;
            }
            console.error("TUI_SCROLLVIEW_BORDER_OK");
            exit(0);
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
