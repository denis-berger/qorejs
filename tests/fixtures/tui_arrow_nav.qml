import QtQml 2.15
import Tui 1.0

// Directional (arrow-key) focus navigation across a 2x3 grid of buttons.
// Columns align because same-column buttons share identical text (= width).
//
//   row 0:  a("1")  b("2")  c("3")
//   row 1:  d("1")  e("2")  f("3")
//
// Drive: Right, Right, Right(no-wrap), Down, Left, Left, Up, Enter.
// Expected focus-gain log: a;b;c;f;e;d;a;

Screen {
    id: root
    property string log: ""

    function gain(name) { root.log += name + ";" }

    Vbox {
        Hbox {
            Button { id: a; text: "1"; focus: true; onActiveFocusChanged: if (activeFocus) root.gain("a") }
            Button { id: b; text: "2"; focus: true; onActiveFocusChanged: if (activeFocus) root.gain("b") }
            Button { id: c; text: "3"; focus: true; onActiveFocusChanged: if (activeFocus) root.gain("c") }
        }
        Hbox {
            Button { id: d; text: "1"; focus: true; onActiveFocusChanged: if (activeFocus) root.gain("d") }
            Button { id: e; text: "2"; focus: true; onActiveFocusChanged: if (activeFocus) root.gain("e") }
            Button { id: f; text: "3"; focus: true; onActiveFocusChanged: if (activeFocus) root.gain("f") }
        }
    }

    Component.onCompleted: console.log("READY")

    onKeyPressed: function(key, text) {
        if (key === Key.Enter) {
            console.log("LOG:" + root.log)
            if (root.log.indexOf("a;b;c;f;e;d;a;") !== -1) {
                console.log("ARROW_NAV_OK")
                exit(0)
            } else {
                console.log("FAIL: " + root.log)
                exit(1)
            }
        }
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.log("FAIL: timeout"); exit(1) } }
}
