import QtQml 2.15
import Tui 1.0

// Focused Input in overwrite mode → blinking-block DECSCUSR (ESC[1 q).

Screen {
    id: root
    Input { id: inp; focus: true; overwriteMode: true; text: "hi" }

    Component.onCompleted: setTimeout(function() {
        var f = root.lastOutputString();
        var ESC = String.fromCharCode(27);
        if (f.indexOf(ESC + "[1 q") === -1) {
            console.error("FAIL: no blinking-block DECSCUSR (ESC[1 q)");
            exit(1);
        }
        if (f.indexOf(ESC + "[5 q") !== -1) {
            console.error("FAIL: bar shape present in overwrite mode");
            exit(1);
        }
        console.error("HWCURSOR_OVERWRITE_OK");
        exit(0);
    }, 50);

    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
