import QtQml
import Tui

// Two Screens on the one terminal: the second is refused. It never gets a size then, so
// `columns` stays 0. Needs a real terminal.
Screen {
    id: a
    Label { text: "A" }

    Component {
        id: screenB
        Screen { Label { text: "B" } }
    }

    Timer { interval: 80; running: true; onTriggered: {
        var b = null
        try { b = screenB.createObject(null) } catch (e) {}
        var rejected = (b === null) || (b.columns === 0)
        var aLive = a.columns > 0
        console.error((rejected && aLive) ? "REJECT_OK"
                                          : "REJECT_FAIL aCols=" + a.columns
                                            + " bCols=" + (b ? b.columns : "null"))
        if (b) b.destroy()
        Qt.exit(0)
    } }
}
