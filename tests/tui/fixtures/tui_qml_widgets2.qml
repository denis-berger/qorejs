import QtQml
import Tui as T
import TuiQml as Q

// Skin-vs-fast-path parity for the host-only List/Table twins. Each C++ widget
// is rendered twice with identical props: once under the TuiQml DefaultSkin
// (the C++ host delegates paint to the host-reading appearance) and once on the
// C++ fast path (no skin in scope). The rendered rows must match byte-for-byte —
// proving the skin appearance reproduces the C++ paint exactly. (The leaf twins
// — Label/Button/Checkbox/Progress/Spinner — are covered by tui_qml_widgets.qml;
// Stack behavior by test_tui_stack.sh.) Assertions run one event-loop tick after
// construction (a Timer) so layout/render settle. Results go to stderr.
T.Screen {
    id: root

    T.Vbox {
        // List (3 rows each) — skin rows 0-2, fast rows 3-5
        T.Vbox {
            skin: Q.DefaultSkin {}
            T.List { model: ["alpha", "beta", "gamma"] }
        }
        T.List { model: ["alpha", "beta", "gamma"] }

        // Table (header + 2 rows each) — skin rows 6-8, fast rows 9-11
        T.Vbox {
            skin: Q.DefaultSkin {}
            T.Table {
                columns: [{ header: "Name", width: 6, key: "n" }, { header: "Age", width: 3, key: "a" }]
                model: [{ n: "Bob", a: "30" }, { n: "Sue", a: "25" }]
            }
        }
        T.Table {
            columns: [{ header: "Name", width: 6, key: "n" }, { header: "Age", width: 3, key: "a" }]
            model: [{ n: "Bob", a: "30" }, { n: "Sue", a: "25" }]
        }
    }

    property var fails: []
    function eq(label, a, b) { if (a !== b) fails.push(label + ": " + JSON.stringify(a) + " != " + JSON.stringify(b)); }
    function ck(cond, label) { if (!cond) fails.push(label); }

    function check() {
        var L = root.inspect().split("\n");

        eq("list-0", L[0], L[3]);
        eq("list-1", L[1], L[4]);
        eq("list-2", L[2], L[5]);
        eq("table-h", L[6], L[9]);
        eq("table-0", L[7], L[10]);
        eq("table-1", L[8], L[11]);

        // Sanity: the rendered content actually contains the expected glyphs.
        ck(L[0].indexOf("> alpha") >= 0, "list marker: " + JSON.stringify(L[0]));
        ck(L[6].indexOf("Name") >= 0 && L[6].indexOf("Age") >= 0, "table header: " + JSON.stringify(L[6]));

        if (fails.length > 0) {
            for (var i = 0; i < fails.length; ++i) console.error("FAIL " + fails[i]);
            console.error("--- frame ---");
            console.error(root.inspect());
            exit(1);
        } else {
            console.error("QMLWIDGETS2_OK");
            exit(0);
        }
    }

    Timer { interval: 100; running: true; repeat: false; onTriggered: root.check() }
}
