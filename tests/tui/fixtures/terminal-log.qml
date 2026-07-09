import QtQml
import Tui

// Byte-level pin of TuiTerminal::log() (the verbatim reproduction of the old
// InlineRegion::log byte stream, Slice B): region-top CUP + ED clear, the text
// with embedded LF converted to CR+LF, then a trailing SGR-reset + cursor-hide.
// log() writes synchronously (not via present()), so the bytes are in the
// capture immediately after the call. Signals pass/fail via the process EXIT
// CODE (Qt.exit) — InlineRegion routes console.* into the scrollback, not fd 2.
// Run under QOREJS_TTY=buffer.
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
