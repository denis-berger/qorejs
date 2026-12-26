import QtQml
import Tui

// Served by test-serve-mouse.sh. No diff, so that a text is in the output in one piece.
Screen {
    diffEnabled: false
    mouseMode: Screen.Implicit
    Label { id: label; text: "mouse app"; onPressed: (ev) => label.text = "clicked " + ev.x + "," + ev.y }
}
