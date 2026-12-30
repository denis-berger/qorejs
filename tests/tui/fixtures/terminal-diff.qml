import QtQml
import Tui

// When an InlineRegion is drawn as a whole, and when only what changed
// (011-tui-terminal-abstraction.md): whole the first time and after a resize, with an erase
// before it. Run with QOREJS_TTY=buffer. The exit code is the result: console.* would go into the
// region.
InlineRegion {
    id: root
    regionHeight: 3
    Label { id: lbl; text: "AAAA" }

    Timer {
        interval: 50; running: true; repeat: true
        property int step: 0
        property string cap0: ""
        property string cap1: ""
        onTriggered: {
            step = step + 1
            var cap = root.ttyCapturedOutput()
            if (step === 1) {
                cap0 = cap                                     // first frame = full
                lbl.text = "AAZA"                              // mutate 1 cell -> diff
            } else if (step === 2) {
                cap1 = cap.slice(cap0.length)                  // diff frame
                root.ttyResize(40, 24)                         // region change -> full
            } else if (step === 3) {
                var cap2 = cap.slice(cap0.length + cap1.length)   // resize frame = full
                var erase0    = cap0.indexOf("\x1b[J") >= 0        // full path has ED
                var diffShort = cap1.length < cap0.length         // diff < full
                var noEraseD  = cap1.indexOf("\x1b[J") < 0        // diff path: no ED
                var erase2    = cap2.indexOf("\x1b[J") >= 0        // resize -> full -> ED
                var fullBig   = cap2.length > cap1.length
                var ok = cap0.length > 0 && cap1.length > 0 && cap2.length > 0
                         && erase0 && diffShort && noEraseD && erase2 && fullBig
                Qt.exit(ok ? 0 : 1)
            }
        }
    }
}
