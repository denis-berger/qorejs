import QtQml
import Tui
import TuiQml as Q

// TuiQml default-skin parity with the C++ perf skin (fixtures/tui-styled-text.qml):
// the Label/List appearances must render Label.spans and List.highlightRanges as
// the same per-character SGR overlays (bold + highlight color) over the base.
// Wraps the same widget tree in a DefaultSkin and inspects the rendered frame's
// truecolor SGR via lastOutputString() (inspect() exposes only text, not color).

Screen {
    id: root

    Vbox {
        skin: Q.DefaultSkin {}

        Label {
            text: "abcdef"
            fg: 0x00FF00                                   // base green
            // "cd" → bold red (0xFF0000 = 255;0;0)
            spans: [ { start: 2, length: 2, fg: 0xFF0000, attrs: Attr.Bold } ]
        }

        List {
            model: ["alpha", "bravo"]
            currentIndex: -1                               // no selection styling
            fg: 0x00FF00
            highlightFg: 0x0000FF                          // matched chars blue (0;0;255)
            highlightAttrs: Attr.Bold
            // alpha: highlight 'l','p' (idx 1,2); bravo: highlight 'r' (idx 2)
            highlightRanges: [ [1, 2], [2] ]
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

        // Label "cd" → bold red overlay.
        need("1;38;2;255;0;0m", "Label span (bold red)");
        // List matched chars → bold blue overlay.
        need("1;38;2;0;0;255m", "List highlight (bold blue)");
        // Base green still present (the overlay didn't swallow the whole row).
        need("38;2;0;255;0m", "base green");

        console.error("STYLED_SKIN_OK");
        exit(0);
    }
}
