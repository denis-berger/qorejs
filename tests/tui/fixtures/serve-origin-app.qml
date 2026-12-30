import QtQml
import Tui

// For test-serve-origin.sh: each client has another `tag`, which is written while the document is made
// and from a Timer.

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
