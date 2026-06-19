import QtQml
import Tui

// SelectionList programmatic API (no key input): toggle/isSelected,
// selectAll/clearSelection, and the model-shrink path that drops out-of-range
// selection and clamps the cursor with a currentIndexChanged notification.
// Complements the key-driven test-tui-selectionlist.sh.

Screen {
    id: root
    property int currentNotifs: 0

    SelectionList {
        id: sl
        model: ["A", "B", "C", "D", "E"]
        onCurrentIndexChanged: root.currentNotifs++
    }

    Component.onCompleted: {
        // toggle + isSelected
        sl.toggle(0); sl.toggle(2);
        if (!sl.isSelected(0) || sl.isSelected(1) || !sl.isSelected(2)) {
            console.error("FAIL: toggle/isSelected"); Qt.exit(1);
        }
        // selectedIndexes / selectedItems are sorted, QList-not-Array.
        if (sl.selectedIndexes.length !== 2 ||
            sl.selectedIndexes[0] !== 0 || sl.selectedIndexes[1] !== 2) {
            console.error("FAIL: selectedIndexes [" + sl.selectedIndexes[0] + "," +
                          sl.selectedIndexes[1] + "]"); Qt.exit(1);
        }
        if (sl.selectedItems.length !== 2 ||
            sl.selectedItems[0] !== "A" || sl.selectedItems[1] !== "C") {
            console.error("FAIL: selectedItems [" + sl.selectedItems[0] + "," +
                          sl.selectedItems[1] + "]"); Qt.exit(1);
        }

        // selectAll / clearSelection
        sl.selectAll();
        if (sl.selectedIndexes.length !== 5) {
            console.error("FAIL: selectAll len=" + sl.selectedIndexes.length); Qt.exit(1);
        }
        sl.clearSelection();
        if (sl.selectedIndexes.length !== 0) {
            console.error("FAIL: clearSelection len=" + sl.selectedIndexes.length); Qt.exit(1);
        }

        // Select head + tail, put the cursor on the tail, then shrink the model:
        // the out-of-range selection (E@4) is dropped, only A@0 survives, and the
        // cursor clamps 4 -> 1 with a notification.
        sl.toggle(0); sl.toggle(4);
        sl.currentIndex = 4;
        var before = root.currentNotifs;
        sl.model = ["A", "B"];
        if (sl.count !== 2) { console.error("FAIL: count=" + sl.count); Qt.exit(1); }
        if (sl.isSelected(4) || sl.selectedIndexes.length !== 1 || sl.selectedIndexes[0] !== 0) {
            console.error("FAIL: shrink selection len=" + sl.selectedIndexes.length); Qt.exit(1);
        }
        if (sl.currentIndex !== 1) {
            console.error("FAIL: cursor clamp ix=" + sl.currentIndex); Qt.exit(1);
        }
        if (root.currentNotifs <= before) {
            console.error("FAIL: no currentIndexChanged on shrink"); Qt.exit(1);
        }

        console.error("SELLIST_API_OK");
        Qt.exit(0);
    }
}
