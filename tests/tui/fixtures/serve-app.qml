import QtQml
import Tui

// Minimal Screen served by `qorejs --serve` (test-serve-remote-ui.sh). Renders a
// marker so the client can confirm a frame arrived, and emits `done` on 'q' so
// the served session tears down (server closes the socket -> client sees a
// disconnect). Never calls Qt.quit()/exit() — that would kill the whole --serve
// host; signalling `done` lets the host tear this session down and resume.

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
