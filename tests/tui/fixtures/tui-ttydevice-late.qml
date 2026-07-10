import QtQml
import Tui

// ttyDevice is a construction-time property: setting it after the Screen has
// started must be rejected (the tty is live; a swap would race render/input).
// Run under QOREJS_TTY=buffer so initTerminal runs to completion (BufferAnsiTty
// isInteractive) and m_initDone is set — the guard the setter checks.
//
// Set ttyDevice (to any QObject — the Screen itself) one tick after completion
// and assert: (a) the qWarning fires, (b) no swap/crash, (c) ttyDevice stays
// null (the write was refused, so the property didn't change).
Screen {
    id: screen

    Label { text: "hi" }

    Timer {
        interval: 0; repeat: false; running: true
        onTriggered: {
            screen.ttyDevice = screen          // refused: Screen already started
            if (screen.ttyDevice === null)
                console.error("TTYDEVICE_LATE_REJECTED")
            else
                console.error("FAIL: ttyDevice was accepted after start")
            exit(0)
        }
    }

    Timer {
        interval: 2000; repeat: false; running: true
        onTriggered: { console.error("FAIL: late-set timer never ran"); exit(1) }
    }
}
