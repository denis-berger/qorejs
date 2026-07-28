import QtQml
import Tui

// Served Screen that TALKS: one log record per tick, so test-serve-log.sh can
// assert the record reaches the peer over the screen seam's control channel
// (§6.4). Same quit contract as serve-app.qml — `done` on 'q', never Qt.quit().

Screen {
    id: screen
    signal done()

    Label { text: "SERVE_MARK" }

    property Timer chatter: Timer {
        interval: 100; repeat: true; running: true
        onTriggered: console.info("DEVICE_SAYS_HELLO")
    }

    onKeyPressed: (key, text) => {
        if (text === "q")
            screen.done()
    }
    onInterrupted: screen.done()
}
