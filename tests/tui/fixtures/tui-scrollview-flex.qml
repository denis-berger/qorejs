import QtQml 2.15
import Tui 1.0

// Regression: a ScrollView sized by flex (Tui.fillHeight / flexGrow), with no
// explicit height, must derive its viewport from its parent and scroll its
// (taller) content. Previously the content's intrinsic height inflated the
// viewport node — and every ancestor — so the viewport equalled the content
// and scrollY was always clamped to 0 (the user "cannot navigate").
//
// The outer Vbox is a fixed 8-row box, so the result is independent of the
// real terminal size: viewport == 8, content == 40, max scroll == 32.

Screen {
    id: root

    Vbox {
        id: box
        height: 8

        ScrollView {
            id: sv
            Tui.fillWidth: true
            Tui.fillHeight: true     // flex-sized viewport, NOT an explicit height
            contentHeight: 40

            Vbox {
                Repeater {
                    model: 40
                    delegate: Label { text: "line " + index; Tui.fillWidth: true }
                }
            }
        }
    }

    Timer {
        interval: 120; running: true; repeat: false
        onTriggered: {
            // The flex viewport must be smaller than the content (here, the
            // fixed 8-row box), proving the content didn't inflate it.
            if (sv.height <= 0 || sv.height >= 40) {
                console.error("FAIL: viewport not constrained: height=" + sv.height);
                exit(1); return;
            }
            // Attempt to scroll far past the end; it must clamp to a positive
            // offset (content - viewport), not 0.
            sv.scrollY = 1000;
            if (sv.scrollY <= 0) {
                console.error("FAIL: scrollY clamped to " + sv.scrollY +
                              " (viewport==content, cannot scroll)");
                exit(1); return;
            }
            if (sv.scrollY !== 40 - sv.height) {
                console.error("FAIL: scrollY=" + sv.scrollY +
                              " expected " + (40 - sv.height));
                exit(1); return;
            }
            console.error("TUI_SCROLLVIEW_FLEX_OK");
            exit(0);
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
