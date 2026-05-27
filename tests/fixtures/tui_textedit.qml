import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    TextEdit {
        id: te
        Tui.fillWidth: true
        Tui.fillHeight: true
        text: "line one\nline two\nline three"
    }

    Component.onCompleted: {
        if (te.lineCount !== 3) {
            console.error("FAIL: lineCount=" + te.lineCount);
            exit(1);
        }
        if (te.cursorRow !== 0 || te.cursorCol !== 0) {
            console.error("FAIL: cursor not at origin");
            exit(1);
        }
        var snap = root.inspect();
        if (snap.indexOf("line one") < 0) {
            console.error("FAIL: line one missing: " + snap);
            exit(1);
        }
        if (snap.indexOf("line three") < 0) {
            console.error("FAIL: line three missing: " + snap);
            exit(1);
        }

        // Set text clears and resets
        te.text = "hello";
        if (te.lineCount !== 1) {
            console.error("FAIL: lineCount after set=" + te.lineCount);
            exit(1);
        }

        console.error("TUI_TEXTEDIT_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true;
            onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
