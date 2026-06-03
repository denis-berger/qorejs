import QtQml 2.15
import Tui 1.0

// Checkbox: Space key toggles checked and emits toggled().

Screen {
    id: root

    Vbox {
        padding: 1

        Checkbox {
            id: cb
            text: "Enable"
            focus: true
            property int toggleCount: 0
            onToggled: toggleCount++
        }
    }

    Component.onCompleted: console.log("READY")

    onKeyPressed: function(key, text) {
        // 'q' to bail out if test driver gets confused
        if (key === 113) exit(1)

        // After Space arrives we expect a single toggle; verify state and exit.
        if (key === 0x20) {
            // keyEvent on Checkbox runs before this signal fires here? No —
            // keyPressed on Screen fires only when not consumed. So we won't
            // see Space if Checkbox swallowed it. Use a Timer to verify.
        }
    }

    Timer {
        interval: 100
        repeat: true
        running: true
        property int step: 0
        onTriggered: {
            step++;
            if (step === 3) {
                if (!cb.checked) {
                    console.error("FAIL: not checked after Space; count=" + cb.toggleCount);
                    exit(1);
                }
                if (cb.toggleCount !== 1) {
                    console.error("FAIL: toggled emitted " + cb.toggleCount + " times");
                    exit(1);
                }
                console.error("TOGGLE_OK");
                exit(0);
            }
        }
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
