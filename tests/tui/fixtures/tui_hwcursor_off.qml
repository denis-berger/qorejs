import QtQml 2.15
import Tui 1.0

// Screen.hardwareCursor: false → full fallback: real cursor always hidden,
// no DECSCUSR shape; the focused Input uses its painted cell.

Screen {
    id: root
    hardwareCursor: false
    Input { id: inp; focus: true; text: "hi" }

    Component.onCompleted: setTimeout(function() {
        var f = root.lastOutputString();
        var ESC = String.fromCharCode(27);
        if (f.indexOf(ESC + "[?25l") === -1) {
            console.error("FAIL: cursor not hidden with hardwareCursor off");
            exit(1);
        }
        if (f.indexOf(ESC + "[5 q") !== -1 || f.indexOf(ESC + "[1 q") !== -1) {
            console.error("FAIL: DECSCUSR emitted with hardwareCursor off");
            exit(1);
        }
        console.error("HWCURSOR_OFF_OK");
        exit(0);
    }, 50);

    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
