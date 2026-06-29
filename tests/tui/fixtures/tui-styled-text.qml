import QtQml
import Tui

// Styled spans: Label.spans + List.highlightRanges should emit per-character
// SGR overlays (bold + highlight color) over the base style. Rendered to the
// pty so the raw ANSI can be grepped (inspect() only exposes text, not color).

Screen {
    id: root

    Vbox {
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

    // give the first frame time to flush, then leave
    Timer { interval: 400; running: true; onTriggered: Qt.exit(0) }
}
