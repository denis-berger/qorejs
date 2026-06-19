import QtQml
import Tui

// v0.11 glyph layer: the chrome-character sibling of the color palette.  Proves
// each glyph role swaps its preset chars via a Theme (border/button/toggle/
// scrollbar/marker), the tree-walk cascade, and the `unicode:false` ASCII
// fallback in an isolated subtree.  Assertions read the rendered char grid
// (root.inspect()); results go to stderr so the live frame is not corrupted.
Screen {
    id: root

    theme: Theme {
        unicode: true
        borderStyle: "double"     // ╔═╗║╚╝
        buttonStyle: "angles"     // <  >
        toggleStyle: "parens"     // (•) / ( )
        scrollbarStyle: "full-block"  // █
        markerStyle: "arrow"      // →
    }

    Vbox {
        Item { border: true; borderTitle: "B"; width: 8; height: 3 }  // double border
        Button { text: "OK" }                       // < OK >
        Checkbox { text: "C"; checked: true }       // (•) C
        List { width: 6; height: 2; model: ["a", "b"]; currentIndex: 0 }  // → a
        ScrollView {
            width: 6; height: 2; showScrollBar: true
            Vbox {                                   // 4 rows overflow height 2
                Label { text: "l1" }
                Label { text: "l2" }
                Label { text: "l3" }
                Label { text: "l4" }
            }
        }

        Item {
            // Isolated, ASCII-forced subtree: border falls back to '+',
            // toggle to '[x]', regardless of the root's unicode preset.
            theme: Theme { inherit: false; unicode: false }
            Item { border: true; width: 6; height: 3 }   // + - | ascii border
            Checkbox { id: asciiCb; text: "D"; checked: true }  // [x] D
        }
    }

    Component.onCompleted: {
        var snap = root.inspect();
        var failed = false;

        function need(ch, what) {
            if (snap.indexOf(ch) < 0) {
                console.error("FAIL: " + what + " (missing " + JSON.stringify(ch) + ")");
                failed = true;
            }
        }

        need("╔", "double border top-left");     // ╔
        need("< OK >", "angle button delimiters");
        need("(•)", "parens toggle on");          // (•)
        need("→", "arrow marker");                // →
        need("█", "full-block scrollbar thumb");  // █
        need("[x] D", "ascii toggle in unicode:false subtree");
        // The unicode:false subtree's border must be ASCII, never the double set.
        need("+", "ascii border corner in isolated subtree");

        if (failed) { console.error(snap); Qt.exit(1); }
        else { console.error("GLYPH_OK"); Qt.exit(0); }
    }
}
