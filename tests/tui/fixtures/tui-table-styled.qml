import QtQml
import Tui

// A cell of a Table can be { text, fg?, bg?, attrs? }: its colours win over those of the row and of
// the selection, its attributes are added. On a real terminal, as inspect() has no colours.

Screen {
    id: root

    Table {
        id: tbl
        focus: true
        columns: [
            { header: "Host",  width: 10, key: "name" },
            { header: "State", width: 8,  key: "state" }
        ]
        model: [
            { name: "router1", state: { text: "UP",   fg: 0x00FF00 } },  // green
            { name: "router2", state: { text: "DOWN", fg: 0xFF0000 } },  // red
            { name: "router3", state: "UP" }                              // plain — no cell color
        ]
    }

    // Let the first frame flush, then leave (quirk #7: exit from a Timer, not
    // Component.onCompleted).
    Timer { interval: 200; running: true; onTriggered: Qt.exit(0) }
}
