import QtQml
import Tui

// Byte-level pin of TuiTerminal::present() force rule on InlineBottom
// (plan 011-tui-terminal-abstraction.md Slice B). Captures the actual wire bytes
// via BufferAnsiTty and asserts the three "stale-diff" causes:
//   - first frame        -> FULL (region-top ED erase prefix + emitFull)
//   - 1-cell mutate      -> DIFF (shorter; NO erase prefix)
//   - ttyResize (region) -> FULL again (erase prefix returns)
// Signals pass/fail via the process EXIT CODE (Qt.exit), not console.* —
// InlineRegion installs tuiMessageHandler, which routes console output into
// the scrollback instead of fd 2. Run under QOREJS_TTY=buffer.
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
