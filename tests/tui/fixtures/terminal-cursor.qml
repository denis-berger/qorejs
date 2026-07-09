import QtQml
import Tui

// Byte-level pin of the cursor path inside present() (moved out of the old
// appendCursorSequence in Slice B). A focused text widget emits "\x1b[?25h"
// (show) + DECSCUSR; flipping hardwareCursor off makes the next frame emit
// "\x1b[?25l" (hide). Captures wire bytes via BufferAnsiTty; signals pass/fail
// via the process EXIT CODE (Qt.exit). Run under QOREJS_TTY=buffer.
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
