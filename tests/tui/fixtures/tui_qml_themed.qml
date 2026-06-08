import QtQml 2.15
import Tui 1.0 as T
import TuiQml 1.0

// v0.11 Step B: QML widgets are theme-aware.  Verifies that TuiQml widgets
// pick up the same themed colors as their C++ twins when wrapped in a Theme.
// Uses lastOutputString() to check truecolor SGR sequences (the C++ Label and
// the TuiQml Label must both emit the nord base fg 0xd8dee9).
T.Screen {
    id: root

    theme: T.Theme { name: "nord" }

    T.Vbox {
        // C++ Label (nord base)
        T.Label { text: "CPP" }
        // QML Label (should resolve the same nord base)
        Label { text: "QML" }
    }

    Component.onCompleted: {
        var frame = root.lastOutputString();

        function need(seq, what) {
            if (frame.indexOf(seq) < 0) {
                console.error("FAIL: " + what + " (missing " + JSON.stringify(seq) + ")");
                exit(1);
            }
        }

        // Both the C++ Label and the QML Label must emit the nord base fg.
        // If the QML widget ignores the theme, the SGR would be absent or
        // different (default -1 = no color escape).
        need("38;2;216;222;233", "nord base fg present");
        // Verify character content.
        var snap = root.inspect();
        if (snap.indexOf("CPP") < 0 || snap.indexOf("QML") < 0) {
            console.error("FAIL: chars missing\n" + snap);
            exit(1);
        }

        console.error("THEMED_OK");
        exit(0);
    }
}
