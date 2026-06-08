import QtQml 2.15
import Tui 1.0 as T
import TuiQml 1.0

// Parity proof for the v0.11 step-4 QML port of Input/TextEdit: each pure-QML
// widget (TuiQml) sits directly above its C++ twin (Tui) with identical props,
// and the rendered cells must match byte-for-byte. Neither is focused, so no
// cursor differences leak into the cell comparison. Results go to stderr.
T.Screen {
    id: root

    Vbox {
        // line 0 / 1 — Input (single row each)
        Input   { text: "hi" }
        T.Input { text: "hi" }

        // lines 2-3 / 4-5 — TextEdit (two lines each)
        TextEdit   { text: "hello\nworld" }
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
            exit(1);
        } else {
            console.error("QMLINPUT_OK");
            exit(0);
        }
    }

    Timer { interval: 100; running: true; repeat: false; onTriggered: root.check() }
}
