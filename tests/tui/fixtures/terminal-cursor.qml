import QtQml
import Tui

// A text widget with the focus shows the cursor ("\x1b[?25h") and gives it a form; without
// hardwareCursor it is hidden ("\x1b[?25l"). The exit code is the result. Run with
// QOREJS_TTY=buffer.
Screen {
    id: root
    Input { focus: true }

    Timer {
        interval: 50; running: true; repeat: true
        property int step: 0
        property int len0: 0
        onTriggered: {
            step = step + 1
            var cap = root.ttyCapturedOutput()
            if (step === 1) {
                // grantInitialFocus -> Input focused -> a render showed the cursor.
                var shown = cap.indexOf("\x1b[?25h") >= 0
                len0 = cap.length
                root.hardwareCursor = false                 // -> scheduleRender -> hide
                if (!shown) Qt.exit(1)
            } else if (step === 2) {
                var frame = cap.slice(len0)
                var hidden = frame.indexOf("\x1b[?25l") >= 0
                Qt.exit(hidden ? 0 : 1)
            }
        }
    }
}
