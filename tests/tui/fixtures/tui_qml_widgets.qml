import QtQml
import Tui
import TuiQml as Q

// Skin-vs-fast-path parity for the host-only leaf twins. Each leaf is rendered
// twice with identical props: once through the TuiQml DefaultSkin (the C++ host
// delegates paint to the host-reading appearance) and once on the C++ fast path
// (no skin in scope). The two rendered rows must match byte-for-byte — proving
// the skin appearance reproduces the C++ paint exactly (the no-skin-parity
// guarantee for Label/Button/Checkbox/Progress/Spinner). Spinner is held at
// frame 0 (running: false) so both render the same cell deterministically.
// Button/Checkbox are left unfocused (their focus highlight is exercised by
// skin_hostread and tui_qml_nav). Results go to stderr.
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

        // Progress — skin row 6, fast row 7. Width is pinned on both so the
        // comparison is about paint (the shared fillBar), not layout: the
        // appearance-delegate path and the fast path size a stretchy widget
        // differently, but paint identically at a fixed width.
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
