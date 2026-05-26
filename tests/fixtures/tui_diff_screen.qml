import QtQml 2.15
import Tui 1.0

// Verify diff-based rendering: frame 2 (after a label change) is shorter
// than frame 1 (initial full redraw) and only contains the new text.
Screen {
    id: root
    property string label: "INITIAL"

    Vbox {
        Label { text: root.label }
    }

    Component.onCompleted: {
        // First render is scheduled via singleShot(0) — wait for it.
        setTimeout(function() {
            var frame1 = root.lastOutputString();
            if (frame1.length === 0) {
                console.error("FAIL: frame1 is empty");
                exit(1);
            }
            if (frame1.indexOf("INITIAL") === -1) {
                console.error("FAIL: frame1 missing INITIAL");
                exit(1);
            }

            // Change label, wait for re-render.
            root.label = "CHANGED";
            setTimeout(function() {
                var frame2 = root.lastOutputString();
                if (frame2.length === 0) {
                    console.error("FAIL: frame2 is empty");
                    exit(1);
                }

                // Frame 2 must contain the new text.
                if (frame2.indexOf("CHANGED") === -1) {
                    console.error("FAIL: frame2 missing CHANGED");
                    exit(1);
                }

                // Diff output must be shorter than the full redraw.
                if (frame2.length >= frame1.length) {
                    console.error("FAIL: frame2 (" + frame2.length + ") not shorter than frame1 (" + frame1.length + ")");
                    exit(1);
                }

                // Frame 2 must NOT contain the old label text.
                if (frame2.indexOf("INITIAL") !== -1) {
                    console.error("FAIL: frame2 contains old text INITIAL");
                    exit(1);
                }

                console.error("DIFF_OK");
                exit(0);
            }, 50);
        }, 20);
    }
}
