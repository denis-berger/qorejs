import QtQml
import Tui as T
import TuiQml as Q

// Skin-vs-fast-path parity for the host-only Input/TextEdit twins. Each C++
// widget is rendered twice with identical props: once under the TuiQml
// DefaultSkin (the C++ host delegates paint to the host-reading appearance) and
// once on the C++ fast path (no skin in scope). Neither is focused, so no
// cursor differences leak into the cell comparison. The rendered rows must match
// byte-for-byte — proving the skin appearance reproduces the C++ paint exactly.
// Results go to stderr.
T.Screen {
    id: root

    T.Vbox {
        // Input (unfocused, fixed text) — skin row 0, fast row 1
        T.Vbox {
            skin: Q.DefaultSkin {}
            T.Input { text: "hi" }
        }
        T.Input { text: "hi" }

        // TextEdit (unfocused, two lines) — skin rows 2-3, fast rows 4-5
        T.Vbox {
            skin: Q.DefaultSkin {}
            T.TextEdit { text: "hello\nworld" }
        }
        T.TextEdit { text: "hello\nworld" }
    }

    property var fails: []
    function eq(label, a, b) { if (a !== b) fails.push(label + ": " + JSON.stringify(a) + " != " + JSON.stringify(b)); }
    function ck(cond, label) { if (!cond) fails.push(label); }

    function check() {
        var L = root.inspect().split("\n");
        eq("input",      L[0], L[1]);
        eq("textedit-0", L[2], L[4]);
        eq("textedit-1", L[3], L[5]);

        // Sanity: content actually rendered.
        ck(L[0].indexOf("hi") >= 0,    "input text: " + JSON.stringify(L[0]));
        ck(L[2].indexOf("hello") >= 0, "textedit l0: " + JSON.stringify(L[2]));
        ck(L[3].indexOf("world") >= 0, "textedit l1: " + JSON.stringify(L[3]));

        if (fails.length > 0) {
            for (var i = 0; i < fails.length; ++i) console.error("FAIL " + fails[i]);
            console.error("--- frame ---");
            console.error(root.inspect());
            exit(1);
        } else {
            console.error("QMLINPUT_OK");
            exit(0);
        }
    }

    Timer { interval: 100; running: true; repeat: false; onTriggered: root.check() }
}
