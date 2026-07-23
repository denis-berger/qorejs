import QtQml
import Tui

// Per-cell styling: a cell value may be { text, fg?, bg?, attrs? } instead of a
// plain string — the schema-driven TUI projection tints bool/enum/status cells
// (the table analogue of the line renderer's open-q #8 coloring). Per-cell fg/bg
// win over base AND selection; attrs compose. Rendered on a pty so the raw ANSI
// can be grepped (inspect() exposes only text, not color).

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
