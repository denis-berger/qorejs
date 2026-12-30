import QtQml
import Tui

// With diffEnabled: false all is drawn again, also when one character changes
// (011-tui-terminal-abstraction.md). Run with QOREJS_TTY=buffer.
Screen {
    id: root
    diffEnabled: false
    Label { id: lbl; text: "AAAA" }

    Timer {
        interval: 50; running: true; repeat: true
        property int step: 0
        property int len0: 0
        onTriggered: {
            step = step + 1
            var cap = root.ttyCapturedOutput()
            if (step === 1) {
                len0 = cap.length                             // first frame(s) = full
                lbl.text = "AAZA"                             // mutate -> still full (diff off)
            } else if (step === 2) {
                var frame2 = cap.slice(len0)                  // full, not a sparse diff
                // A full 80x24 frame is hundreds of bytes; a 1-cell diff is tiny.
                // Self-calibrate against the first full frame length.
                var ok = frame2.length > (len0 * 0.3) && len0 > 0
                Qt.exit(ok ? 0 : 1)
            }
        }
    }
}
