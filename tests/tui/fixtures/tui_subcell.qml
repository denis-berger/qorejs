import QtQml
import Tui
import TuiQml as Q

// Sub-cell precision (v0.12): Progress fills at eighth-of-a-cell granularity
// via left blocks (▏▎▍▌▋▊▉); the ScrollView thumb glides at half-cell (▀▄█)
// precision with a proportional length.  Auto-on when the terminal is unicode;
// whole-cell fallback otherwise / for custom fill chars.  Assertions read the
// rendered char grid (root.inspect()); results go to stderr.
Screen {
    id: root
    theme: Theme { unicode: true }

    Vbox {
        // value 0.55, width 10 → exact 5.5 cells → 5 full █ + a ▌ (4/8) boundary.
        Progress { id: p1; value: 0.55; Tui.preferredWidth: 10; Tui.preferredHeight: 1 }

        // value 0.32, width 10 → exact 3.2 → 3 full █ + a ▎ (2/8) boundary.
        // Exercises a different eighth glyph than p1, guarding the codepoint map.
        Progress { id: p3; value: 0.32; Tui.preferredWidth: 10; Tui.preferredHeight: 1 }

        // The pure-QML twin (TuiQml.Progress) must compute the same eighths.
        // value 0.375, width 10 → 3 full █ + a ▊ (6/8) boundary — a glyph no
        // other widget here produces, so its presence proves the twin's path.
        Q.Progress { id: pq; value: 0.375; Tui.preferredWidth: 10; Tui.preferredHeight: 1 }

        // Custom fill char ⇒ whole-cell fallback: round(5.5)=6 cells "======----".
        Progress {
            id: p2; value: 0.55; filledChar: "="; emptyChar: "-"
            Tui.preferredWidth: 10; Tui.preferredHeight: 1
        }

        // Non-unicode subtree ⇒ whole-cell fallback even with the default block
        // fill: round(5.5)=6 → "██████░░░░" (no partial block). Tests the gate.
        Item {
            theme: Theme { inherit: false; unicode: false }
            Tui.preferredWidth: 10; Tui.preferredHeight: 1
            Progress { id: p4; value: 0.55; Tui.fillWidth: true; Tui.fillHeight: true }
        }

        ScrollView {
            id: sv
            Tui.preferredWidth: 6; Tui.preferredHeight: 4; showScrollBar: true
            Vbox {                                  // 8 rows overflow height 4
                Label{text:"l1"} Label{text:"l2"} Label{text:"l3"} Label{text:"l4"}
                Label{text:"l5"} Label{text:"l6"} Label{text:"l7"} Label{text:"l8"}
            }
        }

        // "pipe" scrollbar preset ⇒ ASCII single-cell "|" thumb (explicit opt-out).
        ScrollView {
            id: sv2
            theme: Theme { scrollbarStyle: "pipe" }
            Tui.preferredWidth: 6; Tui.preferredHeight: 4; showScrollBar: true
            Vbox {
                Label{text:"m1"} Label{text:"m2"} Label{text:"m3"} Label{text:"m4"}
                Label{text:"m5"} Label{text:"m6"} Label{text:"m7"} Label{text:"m8"}
            }
        }
    }

    function check(cond, msg, snap) {
        if (!cond) {
            console.error("FAIL: " + msg);
            console.error("  snap: " + JSON.stringify(snap));
            exit(1);
        }
    }

    Component.onCompleted: {
        sv.scrollY = 1;                             // half-cell offset
        sv2.scrollY = 1;
        setTimeout(function() {
            var snap = root.inspect();

            // Eighth-precision Progress: 5 full blocks + a left-half boundary (4/8).
            check(snap.indexOf("█████▌") >= 0,
                  "Progress sub-cell boundary block (█████▌)", snap);

            // A different eighth glyph (2/8) — guards the codepoint mapping.
            check(snap.indexOf("███▎") >= 0,
                  "Progress sub-cell boundary block (███▎)", snap);

            // TuiQml.Progress twin renders sub-cell too (6/8 glyph, unique here).
            check(snap.indexOf("███▊") >= 0,
                  "TuiQml.Progress twin sub-cell block (███▊)", snap);

            // Custom-char Progress: whole-cell round-to-nearest, no partial block.
            check(snap.indexOf("======") >= 0,
                  "custom-char whole-cell fallback (======)", snap);

            // Non-unicode subtree: default block fill but whole-cell (round=6).
            check(snap.indexOf("██████") >= 0,
                  "non-unicode whole-cell fallback (██████)", snap);

            // Half-cell scrollbar thumb present (proportional, glides ▀/▄).
            check(snap.indexOf("▀") >= 0 || snap.indexOf("▄") >= 0,
                  "scrollbar half-cell thumb (▀/▄)", snap);

            // "pipe" preset keeps the ASCII single-cell thumb.
            check(snap.indexOf("|") >= 0,
                  "pipe scrollbar ASCII opt-out (|)", snap);

            console.error("SUBCELL_OK");
            exit(0);
        }, 50);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1); } }
}
