import QtQml
import Tui

// Two Screens in one process, each with a terminal of its own (QOREJS_TTY=buffer): both draw, and
// what is typed for A does not get to B.
Screen {
    id: a
    Label { text: "A lastKey=" + a.lastKey }

    Component {
        id: screenB
        Screen {
            Label { text: "B second screen" }
        }
    }

    Timer { interval: 50; running: true; onTriggered: {
        var b = screenB.createObject(null)
        if (!b) {
            console.error("MULTI_FAIL second Screen null (guard rejected it?)")
            Qt.quit(); return
        }
        a.ttySendInput("x")
        var aOK = a.lastKey !== 0 && a.ttyCapturedOutput().length > 0
        var bOK = b.ttyCapturedOutput().length > 0
        var bUndisturbed = b.lastKey === 0
        var ok = aOK && bOK && bUndisturbed
        console.error(ok ? "MULTI_SCREEN_OK"
                         : "MULTI_FAIL aOK=" + aOK + " bOK=" + bOK
                           + " bLastKey=" + b.lastKey)
        b.destroy()
        Qt.quit()
    } }
}
