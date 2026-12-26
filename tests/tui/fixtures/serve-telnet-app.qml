import QtQml
import Tui

// Served by test-serve-protocol.sh: shows the size and the keys, in a color that
// tells the color tier. No diff, so that a text is in the output in one piece.
Screen {
    id: screen
    diffEnabled: false
    signal done()
    property string keys: ""

    Label { fg: 0x5faf87; text: "<" + screen.columns + "x" + screen.rows + ">" }
    Label { text: "[" + screen.keys + "]" }

    onKeyPressed: (key, text) => screen.keys += key === Key.Enter ? "E" : text
    onInterrupted: screen.done()
}
