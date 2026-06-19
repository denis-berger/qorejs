import QtQml
import Tui

// Tree: Right expands the cursor node, Down descends, Enter activates a leaf.
// Drive: Right (expand Fruits), Down (cursor Apple), Enter (activate), 'd' dump.
// Expected: count=4 visible rows, currentNode.label="Apple", activated fired.

Screen {
    id: root
    property int activations: 0

    Tree {
        id: tree
        focus: true
        onActivated: root.activations++
        model: [
            { label: "Fruits", children: [ { label: "Apple" }, { label: "Banana" } ] },
            { label: "Veggies", children: [ { label: "Carrot" } ] }
        ]
    }

    Component.onCompleted: console.log("READY")

    onKeyPressed: function(key, text) {
        if (text === "d") {
            var n = tree.currentNode;
            if (tree.count !== 4) {
                console.log("FAIL: count=" + tree.count);
                Qt.exit(1);
            } else if (!n || n.label !== "Apple") {
                console.log("FAIL: currentNode=" + (n ? n.label : "null"));
                Qt.exit(1);
            } else if (root.activations < 1) {
                console.log("FAIL: activated never fired");
                Qt.exit(1);
            } else {
                console.log("TREE_OK");
                Qt.exit(0);
            }
        }
    }

    onInterrupted: Qt.exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.log("FAIL: timeout"); Qt.exit(1) } }
}
