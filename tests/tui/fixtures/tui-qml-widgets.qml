import QtQml
import Tui
import TuiQml as Q

// Label, Button, Checkbox, Progress and Spinner as DefaultSkin draws them and as C++ does: the
// same characters. The Spinner stands still. On stderr.
Screen {
    id: root

    Vbox {
        // Label — skin row 0, fast row 1
        Vbox {
            skin: Q.DefaultSkin {}
            Label { text: "QMLLABEL" }
        }
        Label { text: "QMLLABEL" }

        // Button (unfocused) — skin row 2, fast row 3
        Vbox {
            skin: Q.DefaultSkin {}
            Button { text: "OK" }
        }
        Button { text: "OK" }

        // Checkbox (unchecked) — skin row 4, fast row 5
        Vbox {
            skin: Q.DefaultSkin {}
            Checkbox { text: "Ready" }
        }
        Checkbox { text: "Ready" }

        // Progress: skin row 6, C++ row 7. With a width, as only what is drawn is compared.
        Vbox {
            skin: Q.DefaultSkin {}
            Progress { value: 0.4; showPercent: true; Tui.preferredWidth: 10 }
        }
        Progress { value: 0.4; showPercent: true; Tui.preferredWidth: 10 }

        // Spinner (frame 0) — skin row 8, fast row 9
        Vbox {
            skin: Q.DefaultSkin {}
            Spinner { running: false }
        }
        Spinner { running: false }
    }

    Component.onCompleted: {
        var L = root.inspect().split("\n");

        function eq(label, a, b) {
            if (a !== b) {
                console.error("FAIL " + label + ": " + JSON.stringify(a) + " != " + JSON.stringify(b));
                console.error("--- frame ---");
                console.error(root.inspect());
                exit(1);
            }
        }

        eq("label",    L[0], L[1]);
        eq("button",   L[2], L[3]);
        eq("checkbox", L[4], L[5]);
        eq("progress", L[6], L[7]);
        eq("spinner",  L[8], L[9]);

        console.error("QMLWIDGETS_OK");
        exit(0);
    }
}
