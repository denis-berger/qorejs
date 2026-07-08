import QtQml
import Tui

// Headless, PTY-free proof that BufferAnsiTty wires both directions:
//   - input:  ttySendInput("x")  → dataReceived → KeyParser → scene (lastKey)
//   - output: doRender           → tty->write   → capturedOutput()
// Run under `QOREJS_TTY=buffer`; the runner greps BUFFER_TTY_OK off fd 2 and
// asserts fd 1 stayed empty (BufferAnsiTty captures, never writes the wire).
// Sequenced via a Timer (not Component.onCompleted) so the first render + the
// quit idiom behave under any host.
Screen {
    id: root
    Label { text: "lastKey=" + root.lastKey }
    Timer { interval: 50; running: true; onTriggered: {
        root.ttySendInput("x")
        var ok = root.lastKey !== 0
              && root.ttyCapturedOutput().length > 0
        console.error(ok ? "BUFFER_TTY_OK" : "BUFFER_TTY_FAIL lastKey=" + root.lastKey
                                                    + " captured=" + root.ttyCapturedOutput().length)
        Qt.quit()
    } }
}
