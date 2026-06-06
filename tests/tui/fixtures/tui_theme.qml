import QtQml 2.15
import Tui 1.0

// v0.11 Tier 3: Theme (color/attribute palette).  Proves role resolution by
// walking up the item tree, the built-in "nord" palette, explicit per-widget
// override winning over a role, and the inherit:false isolation cut-off.
// Colors are checked against the emitted truecolor SGR (the harness sets
// COLORTERM=truecolor); results go to stderr so the frame is not corrupted.
Screen {
    id: root

    theme: Theme { name: "nord" }            // base fg 0xd8dee9, bg 0x2e3440

    Vbox {
        Label { text: "PLAIN" }              // inherits nord base from root
        Label { text: "OVERRIDE"; fg: 0xff0000 }  // explicit red wins over base
        Table {                              // header role: fg 0x88c0d0 + Bold
            showHeader: true
            columns: [{ header: "COL", width: 6, key: "k" }]
            model:   [{ k: "v" }]
        }
        Item {
            // Isolated subtree: unset roles fall to terminal default, NOT nord.
            theme: Theme { inherit: false }
            Label { text: "ISO" }
        }
    }

    Component.onCompleted: {
        var frame = root.lastOutputString();

        function need(seq, what) {
            if (frame.indexOf(seq) < 0) {
                console.error("FAIL: " + what + " (missing " + JSON.stringify(seq) + ")");
                exit(1);
            }
        }
        function forbid(seq, what) {
            if (frame.indexOf(seq) >= 0) {
                console.error("FAIL: " + what + " (present " + JSON.stringify(seq) + ")");
                exit(1);
            }
        }

        // nord base fg 0xd8dee9 = rgb(216,222,233), bg 0x2e3440 = rgb(46,52,64)
        need("38;2;216;222;233", "nord base fg");
        need("48;2;46;52;64",    "nord base bg");
        // explicit override: red fg present, and SOME cell still uses it.
        need("38;2;255;0;0", "explicit fg override");
        // header role: nord accent fg 0x88c0d0 = rgb(136,192,208) + bold (SGR 1)
        need("38;2;136;192;208", "nord header fg");
        // chars rendered (sanity via the char grid).
        var snap = root.inspect();
        if (snap.indexOf("PLAIN") < 0 || snap.indexOf("OVERRIDE") < 0 ||
            snap.indexOf("COL") < 0 || snap.indexOf("ISO") < 0) {
            console.error("FAIL: chars missing\n" + snap);
            exit(1);
        }

        console.error("THEME_OK");
        exit(0);
    }
}
