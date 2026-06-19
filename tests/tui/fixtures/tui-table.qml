import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    Table {
        id: tbl
        focus: true
        columns: [
            { header: "Name", width: 10, key: "name" },
            { header: "Age",  width: 5,  key: "age" }
        ]
        model: [
            { name: "Alice", age: "30" },
            { name: "Bob",   age: "25" },
            { name: "Carol", age: "35" }
        ]
    }

    Component.onCompleted: {
        // Model and columns parsed.
        if (tbl.count !== 3) { console.error("FAIL: count=" + tbl.count); exit(1) }
        if (tbl.currentIndex !== 0) { console.error("FAIL: currentIndex"); exit(1) }

        var item = tbl.currentItem;
        if (item.name !== "Alice") { console.error("FAIL: currentItem=" + JSON.stringify(item)); exit(1) }

        // Navigate down.
        tbl.currentIndex = 1;
        if (tbl.currentItem.name !== "Bob") { console.error("FAIL: nav down"); exit(1) }

        // Inspect rendered content.
        var snap = root.inspect();
        if (snap.indexOf("Name") < 0)  { console.error("FAIL: header missing: " + snap); exit(1) }
        if (snap.indexOf("Alice") < 0) { console.error("FAIL: Alice missing: " + snap); exit(1) }
        if (snap.indexOf("Bob") < 0)   { console.error("FAIL: Bob missing: " + snap); exit(1) }

        console.error("TUI_TABLE_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
