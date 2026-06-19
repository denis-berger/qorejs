import QtQml 2.15
import Tui 1.0

// Mouse click on a Table data row selects that row.

Screen {
    id: root
    mouseMode: Screen.Explicit

    Table {
        id: tbl
        mouseEnabled: true
        focus: true
        Tui.fillWidth: true
        Tui.fillHeight: true
        columns: [ { header: "Name", width: 10, key: "name" } ]
        model: [
            { name: "alpha" },
            { name: "bravo" },
            { name: "charlie" }
        ]
        onCurrentIndexChanged: {
            if (currentIndex === 1) { console.error("TABLE_ROW_1"); exit(0); }
        }
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
