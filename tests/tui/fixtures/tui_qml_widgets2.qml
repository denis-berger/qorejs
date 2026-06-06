import QtQml 2.15
import Tui 1.0 as T
import TuiQml 1.0

// Parity proof for the v0.11 step-3 QML widget port: each pure-QML widget
// (TuiQml) is placed directly above its C++ twin (Tui) with identical props,
// and their rendered cells must match byte-for-byte. Stack is checked
// behaviorally. Assertions run one event-loop tick after construction (a
// Timer) so the layout/render — and Stack's cross-document onCompleted —
// have settled. Results go to stderr so the alt-screen frame is not corrupted.
T.Screen {
    id: root

    Vbox {
        // line 0 / 1 — Checkbox
        Checkbox   { text: "Ready"; checked: true }
        T.Checkbox { text: "Ready"; checked: true }

        // line 2 / 3 — Progress
        Progress   { value: 0.4; showPercent: true }
        T.Progress { value: 0.4; showPercent: true }

        // line 4 / 5 — Spinner (both at frame 0 before the event loop runs)
        Spinner   { }
        T.Spinner { }

        // lines 6-8 / 9-11 — List
        List   { model: ["alpha", "beta", "gamma"] }
        T.List { model: ["alpha", "beta", "gamma"] }

        // lines 12-14 / 15-17 — Table (header + 2 rows)
        Table {
            columns: [{ header: "Name", width: 6, key: "n" }, { header: "Age", width: 3, key: "a" }]
            model: [{ n: "Bob", a: "30" }, { n: "Sue", a: "25" }]
        }
        T.Table {
            columns: [{ header: "Name", width: 6, key: "n" }, { header: "Age", width: 3, key: "a" }]
            model: [{ n: "Bob", a: "30" }, { n: "Sue", a: "25" }]
        }

        // Stack — behavioral check only; shows child 1.
        Stack {
            id: stk
            currentIndex: 1
            Label { text: "S0" }
            Label { text: "S1" }
        }
    }

    property var fails: []
    function eq(label, a, b) { if (a !== b) fails.push(label + ": " + JSON.stringify(a) + " != " + JSON.stringify(b)); }
    function ck(cond, label) { if (!cond) fails.push(label); }

    function check() {
        var L = root.inspect().split("\n");

        eq("checkbox", L[0], L[1]);
        eq("progress", L[2], L[3]);
        eq("spinner",  L[4], L[5]);
        eq("list-0", L[6], L[9]);
        eq("list-1", L[7], L[10]);
        eq("list-2", L[8], L[11]);
        eq("table-h", L[12], L[15]);
        eq("table-0", L[13], L[16]);
        eq("table-1", L[14], L[17]);

        // Sanity: the rendered content actually contains the expected glyphs.
        ck(L[0].indexOf("[✓] Ready") >= 0, "checkbox glyph: " + JSON.stringify(L[0]));
        ck(L[2].indexOf("40%") >= 0,       "progress percent: " + JSON.stringify(L[2]));
        ck(L[6].indexOf("> alpha") >= 0,   "list marker: " + JSON.stringify(L[6]));
        ck(L[12].indexOf("Name") >= 0 && L[12].indexOf("Age") >= 0, "table header: " + JSON.stringify(L[12]));

        // Stack: behavioral parity (count + which child is visible), then a swap.
        ck(stk.count === 2, "stack count: " + stk.count);
        ck(!stk.children[0].visible, "stack child0 should be hidden");
        ck(stk.children[1].visible, "stack child1 should be visible");
        stk.currentIndex = 0;
        ck(stk.children[0].visible && !stk.children[1].visible, "stack swap");

        if (fails.length > 0) {
            for (var i = 0; i < fails.length; ++i) console.error("FAIL " + fails[i]);
            exit(1);
        } else {
            console.error("QMLWIDGETS2_OK");
            exit(0);
        }
    }

    Timer { interval: 100; running: true; repeat: false; onTriggered: root.check() }
}
