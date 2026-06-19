import QtQml 2.15
import Tui 1.0

// v0.11 Step C: settable cursorInfo.  A plain Item with cursorCol/cursorRow/
// cursorShape set should cause the Screen to emit the hardware cursor CUP +
// DECSCUSR sequence in the output frame.
Screen {
    id: root
    hardwareCursor: true

    Item {
        id: cursorItem
        focus: true
        cursorScreenCol: 0
        cursorScreenRow: 0
        cursorShape: 5   // blinking bar
    }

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
        console.error("CURSOR_OK");
        exit(0);
    }, 50);

    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
