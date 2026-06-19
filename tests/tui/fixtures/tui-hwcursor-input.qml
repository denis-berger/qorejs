import QtQml 2.15
import Tui 1.0

// Focused Input (insert mode) → frame ends with CUP + blinking-bar DECSCUSR
// (ESC[5 q) + show-cursor (ESC[?25h).

Screen {
    id: root
    Input { id: inp; focus: true; text: "hi" }

    Component.onCompleted: setTimeout(function() {
        var f = root.lastOutputString();
        var ESC = String.fromCharCode(27);
        if (f.indexOf(ESC + "[5 q") === -1) {
            console.error("FAIL: no blinking-bar DECSCUSR (ESC[5 q)");
            exit(1);
        }
        if (f.indexOf(ESC + "[?25h") === -1) {
            console.error("FAIL: cursor not shown (ESC[?25h)");
            exit(1);
        }
        console.error("HWCURSOR_INSERT_OK");
        exit(0);
    }, 50);

    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
