import QtQml
import Tui

// Byte-level pin of the !m_diffEnabled branch of present()'s force rule
// (plan 011-tui-terminal-abstraction.md Slice B): with diffEnabled=false, a frame
// following a 1-cell mutate is still a FULL emit (comparable in size to the
// first full frame), never a sparse diff. Run under QOREJS_TTY=buffer; the
// runner greps TERMINAL_NODIFF_OK off fd 2.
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
