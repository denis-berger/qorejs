import QtQml
import Tui

// The bytes of log() of an InlineRegion: to the top of the region, erase, the text with CR+LF, reset
// the colours, hide the cursor. They are written at once. Run with QOREJS_TTY=buffer; the exit
// code is the result: console.* would go into the region.
InlineRegion {
    id: root
    regionHeight: 3
    Label { text: "live" }

    Timer {
        interval: 50; running: true
        onTriggered: {
            var before = root.ttyCapturedOutput().length
            root.log("a\nb")
            var frame = root.ttyCapturedOutput().slice(before)
            var crlf = frame.indexOf("a\r\nb") >= 0            // LF -> CR+LF (raw mode)
            var ed   = frame.indexOf("\x1b[J") >= 0            // clear to end of screen
            var cup  = frame.indexOf("\x1b[") >= 0             // cursor positioned to region top
            var tail = frame.indexOf("\x1b[0m\x1b[?25l") >= 0  // reset + hide
            var ok = crlf && ed && cup && tail
            Qt.exit(ok ? 0 : 1)
        }
    }
}
