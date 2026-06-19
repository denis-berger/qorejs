import QtQml
import Tui

// SelectionList multi-select: Space toggles the cursor row; cursor moves with
// arrows independently of selection.
// Drive: Space (sel Apple@0), Down, Down (cursor Cherry@2), Space (sel Cherry),
//        'd' dump. Expected selectedIndexes=[0,2], items=[Apple,Cherry].

Screen {
    id: root

    SelectionList {
        id: sl
        focus: true
        model: ["Apple", "Banana", "Cherry", "Date"]
    }

    Component.onCompleted: console.log("READY")

    onKeyPressed: function(key, text) {
        if (text === "d") {
            var idx = sl.selectedIndexes;
            var items = sl.selectedItems;
            if (idx.length !== 2 || idx[0] !== 0 || idx[1] !== 2) {
                console.log("FAIL: indexes len=" + idx.length + " [" + idx[0] + "," + idx[1] + "]");
                Qt.exit(1);
            } else if (items.length !== 2 || items[0] !== "Apple" || items[1] !== "Cherry") {
                console.log("FAIL: items [" + items[0] + "," + items[1] + "]");
                Qt.exit(1);
            } else {
                console.log("SELLIST_OK");
                Qt.exit(0);
            }
        }
    }

    onInterrupted: Qt.exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.log("FAIL: timeout"); Qt.exit(1) } }
}
