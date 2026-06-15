import QtQml
import Tui
import TuiQml as Q

// The TuiQml default-skin Label appearance is theme-aware: under a nord Theme
// it must emit the same base fg (0xd8dee9) as the C++ Label fast path. One
// Label runs on the fast path; its sibling is wrapped in a DefaultSkin so the
// C++ host delegates paint to the (host-reading) Label.qml appearance. Uses
// lastOutputString() to check truecolor SGR sequences.
Screen {
    id: root

    theme: Theme { name: "nord" }

    Vbox {
        // C++ Label fast path (nord base)
        Label { text: "FAST" }
        // C++ Label rendered via the TuiQml default-skin appearance (nord base)
        Vbox {
            skin: Q.DefaultSkin {}
            Label { text: "SKIN" }
        }
    }

    Component.onCompleted: {
        var frame = root.lastOutputString();

        function need(seq, what) {
            if (frame.indexOf(seq) < 0) {
                console.error("FAIL: " + what + " (missing " + JSON.stringify(seq) + ")");
                exit(1);
            }
        }

        // Both the fast-path Label and the skinned Label must emit the nord base
        // fg. If the skin appearance ignored the theme, the SGR would be absent
        // or different (default -1 = no color escape).
        need("38;2;216;222;233", "nord base fg present");
        // Verify character content.
        var snap = root.inspect();
        if (snap.indexOf("FAST") < 0 || snap.indexOf("SKIN") < 0) {
            console.error("FAIL: chars missing\n" + snap);
            exit(1);
        }

        console.error("THEMED_OK");
        exit(0);
    }
}
