// Pure-QML Input + TextEdit (the TuiQml default skin) on a Tui Screen.
// Tab moves between the fields; the TextEdit keeps Tab (inserts 4 spaces).
// The focused widget drives the real terminal cursor (bar in insert mode,
// block in overwrite — toggle with the Insert key). Ctrl+C / Qt.exit to quit.
import Tui
import TuiQml

Screen {
    id: root
    mouseMode: Screen.Implicit

    Vbox {
        Tui.fillWidth: true
        spacing: 1
        padding: 1

        Label { text: "Name (single-line Input):" }
        Input {
            id: name
            focus: true
            Tui.fillWidth: true
            placeholderText: "type your name…"
            onAccepted: status.text = "Hello, " + text + "!"
        }

        Label { text: "Notes (multi-line TextEdit, Tab inserts spaces):" }
        TextEdit {
            id: notes
            Tui.fillWidth: true
            Tui.fillHeight: true
            text: "first line\nsecond line"
        }

        Label { id: status; text: "Tab to move · Enter in Name to greet · Insert toggles overwrite" }
    }
}
