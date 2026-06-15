import QtQml
import Tui

// RadioSet exclusivity + focus-driven selection. The set is the single focus
// stop; Up/Down move+select among the radios (radio groups select on move).
// Initial: first radio (A) checked by the set. Drive:
//   Down (select B), Space (re-select B), Down (select C), Space, 'd' dump
// Expected: only C checked, currentIndex=2, currentValue="C".

Screen {
    id: root
    property int changes: 0

    RadioSet {
        id: rs
        focus: true
        onChanged: root.changes++

        RadioButton { id: a; text: "A" }
        RadioButton { id: b; text: "B" }
        RadioButton { id: c; text: "C" }
    }

    Component.onCompleted: console.log("READY")

    onKeyPressed: function(key, text) {
        if (text === "d") {
            if (a.checked || b.checked || !c.checked) {
                console.log("FAIL: exclusivity a=" + a.checked + " b=" + b.checked + " c=" + c.checked);
                Qt.exit(1);
            } else if (rs.currentIndex !== 2 || rs.currentValue !== "C") {
                console.log("FAIL: index=" + rs.currentIndex + " value=" + rs.currentValue);
                Qt.exit(1);
            } else if (root.changes < 1) {
                console.log("FAIL: changed never fired");
                Qt.exit(1);
            } else {
                console.log("RADIO_OK");
                Qt.exit(0);
            }
        }
    }

    onInterrupted: Qt.exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.log("FAIL: timeout"); Qt.exit(1) } }
}
