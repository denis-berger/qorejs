import QtQml
import Tui

// For the logins of `--serve` (plans/021-remote-authz.md §6): shows `principal`, which the host sets
// before componentComplete, and writes to its log. "q" is `done`.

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
