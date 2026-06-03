import QtQml 2.15
import Tui 1.0

// Focused Input inside a ScrollView (a virtual surface) → the hardware cursor
// is NOT used (buffer-local coords); the frame hides the real cursor and the
// widget falls back to its painted cell.

Screen {
    id: root
    ScrollView {
        Tui.fillWidth: true
        Tui.fillHeight: true
        contentHeight: 10
        Vbox {
            Input { id: inp; focus: true; text: "hi" }
        }
    }

    Component.onCompleted: setTimeout(function() {
        var f = root.lastOutputString();
        var ESC = String.fromCharCode(27);
        if (f.indexOf(ESC + "[?25l") === -1) {
            console.error("FAIL: real cursor not hidden on virtual surface");
            exit(1);
        }
        if (f.indexOf(ESC + "[5 q") !== -1 || f.indexOf(ESC + "[1 q") !== -1) {
            console.error("FAIL: DECSCUSR emitted for widget on virtual surface");
            exit(1);
        }
        console.error("HWCURSOR_SCROLLVIEW_OK");
        exit(0);
    }, 50);

    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
