import QtQml 2.15
import Tui 1.0

// Hierarchical disable: in Implicit mode, a container set to mouseEnabled:"off"
// disables its whole subtree. The Button inside it must NOT receive the click
// even though it would participate by default. A click that lands on the
// disabled subtree falls through and is reported by the Screen handler.

Screen {
    id: root
    mouseMode: Screen.Implicit

    property int btnHits: 0
    property int screenHits: 0

    Vbox {
        id: panel
        padding: 2
        mouseEnabled: "off"          // disables this subtree

        Button {
            id: btn
            text: "Click"
            focus: true
            onClicked: root.btnHits++
        }
    }

    onPressed: function(ev) { root.screenHits++; }

    Timer {
        interval: 200
        repeat: true
        running: true
        property int step: 0
        onTriggered: {
            step++;
            if (step < 3) return;
            // Button must be untouched; screen catches the fall-through press.
            if (btnHits === 0 && screenHits >= 1) {
                console.error("OFF_OK");
                exit(0);
            }
            if (step >= 6) {
                console.error("FAIL btnHits=" + btnHits + " screenHits=" + screenHits);
                exit(1);
            }
        }
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
