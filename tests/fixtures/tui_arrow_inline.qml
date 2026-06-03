import QtQml 2.15
import Tui 1.0

// Directional focus navigation is inherited by InlineRegion (lives on the
// shared TuiScreenBase). Right moves focus from the first button to the second.
//
// Drive: Right (b1 -> b2), Enter. Expected focus-gain log: 1;2;

InlineRegion {
    id: root
    regionHeight: 1
    property string log: ""

    Hbox {
        Button { id: b1; text: "one"; focus: true; onActiveFocusChanged: if (activeFocus) root.log += "1;" }
        Button { id: b2; text: "two"; focus: true; onActiveFocusChanged: if (activeFocus) root.log += "2;"
                 onClicked: {
                     console.error("LOG:" + root.log)
                     if (root.log === "1;2;") {
                         console.error("ARROW_INLINE_OK")
                         exit(0)
                     } else {
                         console.error("FAIL: " + root.log)
                         exit(1)
                     }
                 } }
    }

    Component.onCompleted: console.error("READY")

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
