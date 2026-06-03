import QtQml 2.15
import Tui 1.0

// Focused non-text widget (Button) reports no cursor → frame hides the cursor
// (ESC[?25l) and emits no DECSCUSR shape.

Screen {
    id: root
    Button { text: "X"; focus: true }

    Component.onCompleted: setTimeout(function() {
        var f = root.lastOutputString();
        var ESC = String.fromCharCode(27);
        if (f.indexOf(ESC + "[?25l") === -1) {
            console.error("FAIL: cursor not hidden (ESC[?25l)");
            exit(1);
        }
        if (f.indexOf(ESC + "[5 q") !== -1 || f.indexOf(ESC + "[1 q") !== -1) {
            console.error("FAIL: DECSCUSR shape emitted for non-text widget");
            exit(1);
        }
        console.error("HWCURSOR_BUTTON_OK");
        exit(0);
    }, 50);

    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
