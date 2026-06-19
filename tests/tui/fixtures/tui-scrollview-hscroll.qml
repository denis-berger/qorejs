import QtQml 2.15
import Tui 1.0

// Horizontal overflow: an explicit contentWidth wider than the viewport scrolls
// along X. Viewport width 10, contentWidth 40 → max scrollX == 30. A single
// 40-char Label fills the content width; scrolling reveals later columns.

Screen {
    id: root

    ScrollView {
        id: sv
        focus: true
        width: 10
        height: 3
        contentWidth: 40

        Vbox {
            Label {
                // 40 chars: A-Z (0..25), 0-9 (26..35), a-d (36..39).
                text: "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcd"
                Tui.fillWidth: true
            }
        }
    }

    Timer {
        interval: 120; running: true; repeat: false
        onTriggered: {
            // Initially the left edge is visible, the right tail is not.
            var snap = root.inspect();
            if (snap.indexOf("ABCDEFGHIJ") < 0) {
                console.error("FAIL: left edge not visible: " + snap);
                exit(1); return;
            }

            // Scroll far past the end; must clamp to contentWidth - viewport.
            sv.scrollX = 1000;
            if (sv.scrollX !== 40 - 10) {
                console.error("FAIL: scrollX=" + sv.scrollX + " expected 30");
                exit(1); return;
            }
            // setScrollX already scheduled a re-render; re-check the rendered
            // content on the next frame.
            check.start();
        }
    }

    Timer {
        id: check
        interval: 80; running: false; repeat: false
        onTriggered: {
            var snap = root.inspect();
            // After scrolling to the end, the right tail is visible and the
            // left edge is gone.
            if (snap.indexOf("6789abcd") < 0) {
                console.error("FAIL: right tail not visible after hscroll: " + snap);
                exit(1); return;
            }
            if (snap.indexOf("ABCD") >= 0) {
                console.error("FAIL: left edge still visible after hscroll: " + snap);
                exit(1); return;
            }
            console.error("TUI_SCROLLVIEW_HSCROLL_OK");
            exit(0);
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
