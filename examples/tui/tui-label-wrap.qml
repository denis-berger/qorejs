import QtQml
import Tui

// Word-wrapped Label: a constrained-width paragraph that flows over multiple
// lines.  `lineCount` reports how many rows the wrapped text occupies.

Screen {
    Vbox {
        padding: 1
        spacing: 1

        Label { text: "Wrapping Label demo"; fg: 0x00FF00 }

        Label {
            id: para
            width: 32
            wrap: true
            text: "The quick brown fox jumps over the lazy dog, " +
                  "then wraps neatly to the next line because the " +
                  "label width is constrained to 32 cells."
        }

        Label { text: "lineCount: " + para.lineCount; fg: 0x888888 }
        Label { text: "press Ctrl-C to quit"; fg: 0x888888 }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 15000; running: true; onTriggered: Qt.quit() }
}
