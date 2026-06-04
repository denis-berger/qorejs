import QtQml 2.15
import Tui 1.0

// Verify Popup: closed by default, opens centered on top, captures focus,
// restores focus on close.

Screen {
    id: root

    Vbox {
        padding: 1
        Button { id: bgBtn; text: "BG_BUTTON"; focus: true }
        Label  { text: "BACKGROUND" }
    }

    Popup {
        id: dlg
        width: 24
        height: 5
        border: true
        borderTitle: "Dialog"
        Button { id: okBtn; text: "DIALOG_OK"; focus: true }
    }

    Timer {
        interval: 50
        repeat: true
        running: true
        property int step: 0
        onTriggered: {
            step++;
            if (step === 1) {
                var s = root.inspect();
                if (s.indexOf("BACKGROUND") < 0) { console.error("FAIL: bg missing"); exit(1); }
                if (s.indexOf("DIALOG_OK") >= 0) { console.error("FAIL: dialog visible while closed"); exit(1); }
                if (!bgBtn.activeFocus) { console.error("FAIL: bg button not focused initially"); exit(1); }
                dlg.open = true;

            } else if (step === 2) {
                var s2 = root.inspect();
                if (s2.indexOf("DIALOG_OK") < 0) { console.error("FAIL: dialog not visible when open: " + s2); exit(1); }
                if (s2.indexOf("Dialog") < 0)    { console.error("FAIL: border title missing"); exit(1); }
                if (!okBtn.activeFocus)          { console.error("FAIL: focus did not move into popup"); exit(1); }
                if (bgBtn.activeFocus)           { console.error("FAIL: bg button still focused"); exit(1); }
                dlg.open = false;

            } else if (step === 3) {
                var s3 = root.inspect();
                if (s3.indexOf("DIALOG_OK") >= 0) { console.error("FAIL: dialog still visible after close"); exit(1); }
                if (s3.indexOf("BACKGROUND") < 0) { console.error("FAIL: bg missing after close"); exit(1); }
                if (!bgBtn.activeFocus)           { console.error("FAIL: focus not restored to bg"); exit(1); }
                console.error("POPUP_OK");
                exit(0);
            }
        }
    }

    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
