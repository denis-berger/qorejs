import QtQml
import Tui

// Tree programmatic API (no key input): expandAll/collapseAll, expand/collapse/
// toggle by visible index, currentNode tracking, and the collapse path that
// clamps the cursor with a currentIndexChanged notification.
// Complements the key-driven test-tui-tree.sh.

Screen {
    id: root
    property int currentNotifs: 0

    Tree {
        id: tree
        model: [
            { label: "Fruits",  children: [ { label: "Apple" }, { label: "Banana" } ] },
            { label: "Veggies", children: [ { label: "Carrot" } ] }
        ]
        onCurrentIndexChanged: root.currentNotifs++
    }

    Component.onCompleted: {
        // Collapsed by default: only the two roots are visible.
        if (tree.count !== 2) { console.error("FAIL: initial count=" + tree.count); Qt.exit(1); }

        // expandAll flattens to: Fruits, Apple, Banana, Veggies, Carrot.
        tree.expandAll();
        if (tree.count !== 5) { console.error("FAIL: expandAll count=" + tree.count); Qt.exit(1); }

        // Cursor onto the last row (Carrot).
        tree.currentIndex = 4;
        if (!tree.currentNode || tree.currentNode.label !== "Carrot") {
            console.error("FAIL: currentNode=" + (tree.currentNode ? tree.currentNode.label : "null"));
            Qt.exit(1);
        }

        // Collapsing Veggies (visible index 3) removes Carrot, so the cursor at 4
        // clamps to 3 (Veggies) and must emit currentIndexChanged.
        var before = root.currentNotifs;
        tree.collapse(3);
        if (tree.count !== 4) { console.error("FAIL: collapse count=" + tree.count); Qt.exit(1); }
        if (!tree.currentNode || tree.currentNode.label !== "Veggies") {
            console.error("FAIL: clamp node=" + (tree.currentNode ? tree.currentNode.label : "null"));
            Qt.exit(1);
        }
        if (root.currentNotifs <= before) {
            console.error("FAIL: no currentIndexChanged on collapse-clamp"); Qt.exit(1);
        }

        // collapseAll back to the two roots, then expand/toggle a single node.
        tree.collapseAll();
        if (tree.count !== 2) { console.error("FAIL: collapseAll count=" + tree.count); Qt.exit(1); }
        tree.expand(0);
        if (tree.count !== 4) { console.error("FAIL: expand(0) count=" + tree.count); Qt.exit(1); }
        tree.toggle(0);
        if (tree.count !== 2) { console.error("FAIL: toggle(0) count=" + tree.count); Qt.exit(1); }

        console.error("TREE_API_OK");
        Qt.exit(0);
    }
}
