import QtQml 2.15
import Tui 1.0

// Press bubbles to mouseEnabled parent when the deepest target sets
// ev.accepted = false. Mirrors Qt's accepted-propagation model.

Screen {
    id: root
    mouseMode: Screen.Explicit
    mouseEnabled: true

    property int innerHits: 0
    property int outerHits: 0
    property int screenHits: 0

    Vbox {
        id: outer
        padding: 1
        mouseEnabled: true

        Vbox {
            id: inner
            padding: 1
            mouseEnabled: true

            Label { text: "click here" }

            onPressed: function(ev) {
                root.innerHits++;
                ev.accepted = false;
            }
        }

        onPressed: function(ev) {
            root.outerHits++;
            ev.accepted = false;
        }
    }

    onPressed: function(ev) {
        root.screenHits++;
    }

    Component.onCompleted: console.log("READY")

    Timer {
        interval: 200
        repeat: true
        running: true
        property int step: 0
        onTriggered: {
            step++;
            if (step < 3) return;
            if (innerHits === 1 && outerHits === 1 && screenHits === 1) {
                console.error("BUBBLE_OK");
                exit(0);
            }
            if (step >= 6) {
                console.error("FAIL inner=" + innerHits + " outer=" + outerHits + " screen=" + screenHits);
                exit(1);
            }
        }
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
