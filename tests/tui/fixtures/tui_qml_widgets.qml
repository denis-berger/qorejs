import QtQml 2.15
import Tui 1.0 as T
import TuiQml 1.0

// Proves the pure-QML widget set (TuiQml) renders correctly on top of the
// Tui C++ core, and that a QML Label produces byte-identical cells to the
// C++ Label. Results go to stderr so the alt-screen frame is not corrupted.
T.Screen {
    id: root

    Vbox {                                   // QML Vbox
        Label { text: "QMLLABEL" }           // QML Label   -> row 0
        T.Label { text: "QMLLABEL" }         // C++ Label   -> row 1
        Hbox {                               // QML Hbox
            spacing: 1
            Button { text: "OK"; focus: true }   // QML Button (bordered)
            Button { text: "NO" }
        }
    }

    Component.onCompleted: {
        var lines = root.inspect().split("\n");

        if (lines[0] !== "QMLLABEL") {
            console.error("FAIL qml-label row0: " + JSON.stringify(lines[0]));
            exit(1);
        }
        if (lines[1] !== "QMLLABEL") {
            console.error("FAIL cpp-label row1: " + JSON.stringify(lines[1]));
            exit(1);
        }
        // Equivalence: QML Label cells === C++ Label cells.
        if (lines[0] !== lines[1]) {
            console.error("FAIL equivalence: " + JSON.stringify(lines[0]) +
                          " != " + JSON.stringify(lines[1]));
            exit(1);
        }

        // The two bordered QML Buttons must appear somewhere below.
        var snap = root.inspect();
        if (snap.indexOf("OK") < 0 || snap.indexOf("NO") < 0) {
            console.error("FAIL buttons missing:\n" + snap);
            exit(1);
        }

        console.error("QMLWIDGETS_OK");
        exit(0);
    }
}
