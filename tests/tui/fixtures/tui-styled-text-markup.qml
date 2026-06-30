import QtQml
import Tui

// Layer 2: Label.markup compiles BBCode → text+spans.
//  Row 1: "[fg=#FF0000][b]cd[/b][/fg]" over a green base ⇒ "ab" green,
//         "cd" bold red (1;38;2;255;0;0), "ef" green — same paint as the
//         Layer-1 spans fixture, proving markup feeds the identical path.
//  Row 2: `[[` ⇒ a literal "[", so "[b]lit" renders verbatim (not bold).
//  Row 3: unknown tags pass through verbatim ("[unk]x[/unk]").

Screen {
    id: root

    Vbox {
        Label {
            fg: 0x00FF00
            markup: "ab[fg=#FF0000][b]cd[/b][/fg]ef"
        }
        Label { markup: "[[b]lit" }
        Label { markup: "[unk]x[/unk]" }
    }

    // give the first frame time to flush, then leave
    Timer { interval: 400; running: true; onTriggered: Qt.exit(0) }
}
