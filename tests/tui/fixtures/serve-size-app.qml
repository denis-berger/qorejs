import QtQml
import Tui

// Served by test-serve-size.sh: shows the size the screen took from its client.
// No diff, so that the text is in the output in one piece.

Screen {
    id: screen
    diffEnabled: false
    signal done()

    Label { text: "<" + screen.columns + "x" + screen.rows + ">" }

    onInterrupted: screen.done()
}
