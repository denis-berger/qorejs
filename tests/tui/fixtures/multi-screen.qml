import QtQml
import Tui

// §6 proof: two Screens coexist in one process on one event loop.
// Under QOREJS_TTY=buffer both roots get a BufferAnsiTty
// (ownsControllingTerminal()==false), so the relaxed one-per-process guard lets
// the second construct instead of throwing "only one ... per process". We assert:
//   - the second Screen constructs (createObject non-null; the guard did not bail)
//   - BOTH render into their own captured buffers (independent TuiTerminals)
//   - input routed to A does NOT reach B (per-instance input pipeline)
// Sequenced via a Timer per the host-portable quit idiom.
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
