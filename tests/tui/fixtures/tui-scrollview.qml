import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    ScrollView {
        id: sv
        focus: true
        width: 20
        height: 5
        contentHeight: 10

        Vbox {
            Repeater {
                model: 10
                delegate: Label {
                    text: "line " + index
                    Tui.fillWidth: true
                }
            }
        }
    }

    Component.onCompleted: {
        // Initial scroll at 0.
        if (sv.scrollY !== 0) { console.error("FAIL: scrollY=" + sv.scrollY); exit(1) }

        // Content should show first lines.
        var snap = root.inspect();
        if (snap.indexOf("line 0") < 0) { console.error("FAIL: line 0 missing: " + snap); exit(1) }

        // Scroll down.
        sv.scrollY = 5;
        // Force re-render by scheduling and waiting.
    }

    Timer {
        interval: 100; running: true; repeat: false
        onTriggered: {
            if (sv.scrollY !== 5) { console.error("FAIL: scrollY after set=" + sv.scrollY); exit(1) }

            var snap = root.inspect();
            // After scrolling, line 0 should be out of view and line 5 should be visible.
            if (snap.indexOf("line 5") < 0) {
                console.error("FAIL: line 5 not visible after scroll: " + snap);
                exit(1);
            }

            console.error("TUI_SCROLLVIEW_OK");
            exit(0);
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
