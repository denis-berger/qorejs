import QtQml
import Tui

// QOREJS_TTY=buffer: ttySendInput() is input, capturedOutput() what was drawn, and nothing goes to
// stdout. A Timer, so that the first picture is there.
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
