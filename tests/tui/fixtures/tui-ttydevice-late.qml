import QtQml
import Tui

// ttyDevice can only be set while the Screen is made. Later there is a warning, and it stays null.
// Run with QOREJS_TTY=buffer.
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
