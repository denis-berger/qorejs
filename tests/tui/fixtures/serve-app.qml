import QtQml
import Tui

// For test-serve-remote-ui.sh: a text to wait for, and `done` with "q", after which the host closes
// the connection. Qt.quit() would do the same.

Screen {
    id: screen
    signal done()

    Label { text: "SERVE_MARK" }

    onKeyPressed: (key, text) => {
        if (text === "q")
            screen.done()
    }
    onInterrupted: screen.done()
}
