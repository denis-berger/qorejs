import QtQml 2.15
import Tui 1.0

// A bordered ScrollView reserves the outer 1-cell ring for its border, so the
// scrollable viewport is the INNER area (height - 2) and content is laid out /
// blitted inside the ring. Here height 10 → inner viewport 8, content 40, so
// max scroll == 32. Before the inset fix, the scroll math used the full outer
// height (10), clamping to 30 and hiding the content's top row under the border.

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
