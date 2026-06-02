import QtQml 2.15
import Tui 1.0

// Verify mouseEnabled property works without errors.

Screen {
    id: root
    mouseEnabled: true

    Vbox {
        padding: 1

        Label { text: "Mouse test"; fg: 0x00CC00 }

        Button {
            id: btn
            text: "Click"
            focus: true
            mouseEnabled: true
        }

        Label {
            id: status
            text: "No mouse event yet"
        }
    }

    onPressed: function(ev) {
        status.text = "Mouse: b=" + ev.button + " at (" + ev.x + "," + ev.y + ")";
    }

    Timer {
        interval: 50
        repeat: true
        running: true
        property int step: 0
        onTriggered: {
            step++;
            if (step === 1) {
                if (!root.mouseEnabled) {
                    console.error("FAIL: mouseEnabled not true");
                    exit(1);
                }
                if (!btn.mouseEnabled) {
                    console.error("FAIL: button mouseEnabled not true");
                    exit(1);
                }
                console.error("MOUSE_OK");
                exit(0);
            }
        }
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
