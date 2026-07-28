import QtQml
import Tui

// Served Screen that identifies ITSELF: every session gets its own engine, so
// `tag` is different in every client's instance of this one document. It logs
// the tag twice, from the two places a record can come from — during construction
// (inside the host's load() call, no event to scope it) and from a Timer (async,
// no host frame at all). test-serve-origin.sh asserts a peer sees only its own.

Screen {
    id: screen
    signal done()

    property string tag: "T" + Math.floor(Math.random() * 1000000000)

    Label { text: "ORIGIN_MARK" }

    Component.onCompleted: console.info("LOAD " + screen.tag)

    property Timer chatter: Timer {
        interval: 60; repeat: true; running: true
        onTriggered: console.info("TICK " + screen.tag)
    }

    onKeyPressed: (key, text) => {
        if (text === "q")
            screen.done()
        else if (text.length)
            console.info("KEY " + text + " " + screen.tag)
    }
    onInterrupted: screen.done()
}
