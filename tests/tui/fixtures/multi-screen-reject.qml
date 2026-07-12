import QtQml
import Tui

// §6 invariant: the controlling terminal stays a singleton. Under a real pty
// (isatty -> LocalTtyAnsiTty, ownsControllingTerminal()==true) the FIRST Screen
// claims the terminal; a SECOND controlling-terminal Screen must be rejected by
// the relaxed guard (which throwErrors, leaving init incomplete). We detect the
// reject without leaning on the thrown text: a rejected Screen never runs
// initTerminal to completion, so its columns stay 0, whereas the live A has
// columns > 0. Emit a marker to fd 2 and quit.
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
