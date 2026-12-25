import QtQml
import Tui

// Served Screen for the screen-seam authz tests (plans/021-remote-authz.md §6).
// Declares `principal` — the initial property the host sets BEFORE
// componentComplete under per-peer authorization — and renders it, so a test
// confirms identity reached the document. Emits one log record per tick in a
// named category for the log-grant test. Same quit contract as serve-log-app:
// `done` on 'q', never Qt.quit().

Screen {
    id: screen
    signal done()
    property string principal   // set by the host (§6) before componentComplete

    Label { text: "AUTHZ_OK principal=" + (principal || "(none)") }

    property LoggingCategory devcat: LoggingCategory { name: "authzdev" }
    property Timer chatter: Timer {
        interval: 100; repeat: true; running: true
        onTriggered: console.info(screen.devcat, "AUTHZDEV_SAYS")
    }

    onKeyPressed: (key, text) => {
        if (text === "q")
            screen.done()
    }
    onInterrupted: screen.done()
}
