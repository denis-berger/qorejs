import QtQml
import Tui

// Label.markup, with the colours that the same spans would give.
//  Row 1: "[fg=#FF0000][b]cd[/b][/fg]" on green: "ab" green, "cd" bold red, "ef" green
//  Row 2: `[[` is a "[", so "[b]lit" is text
//  Row 3: what is no tag is text ("[unk]x[/unk]")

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
