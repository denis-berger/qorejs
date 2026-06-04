import QtQml 2.15
import Tui 1.0

// A ScrollView with no size and no flex hint fills its parent (sensible
// default for a viewport) instead of collapsing to 0. Here the parent is a
// fixed 8-row box, so the bare ScrollView must become 8 rows tall and scroll
// its 40-row content.

Screen {
    id: root

    Vbox {
        id: box
        height: 8

        ScrollView {
            id: sv
            contentHeight: 40
            // No fillWidth/fillHeight/flexGrow/width/height — fully unconstrained.

            Vbox {
                Repeater {
                    model: 40
                    delegate: Label { text: "row " + index; Tui.fillWidth: true }
                }
            }
        }
    }

    Timer {
        interval: 120; running: true; repeat: false
        onTriggered: {
            if (sv.height !== 8) {
                console.error("FAIL: bare ScrollView did not fill parent: height=" + sv.height);
                exit(1); return;
            }
            sv.scrollY = 1000;
            if (sv.scrollY !== 40 - 8) {
                console.error("FAIL: scrollY=" + sv.scrollY + " expected 32");
                exit(1); return;
            }
            console.error("TUI_SCROLLVIEW_BARE_OK");
            exit(0);
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
