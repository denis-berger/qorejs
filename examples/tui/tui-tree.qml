import QtQml
import Tui

// Tree: a hierarchical browser. Up/Down move the cursor over visible nodes,
// Right expands (or descends), Left collapses (or ascends), Enter activates a
// leaf. The model is plain nested maps.

Screen {
    Vbox {
        padding: 1
        spacing: 1

        Label { text: "Project (←/→ expand, ↑/↓ move, Enter on a file):"; fg: 0x00FF00 }

        Tree {
            id: tree
            focus: true
            onActivated: chosen.text = "Opened: " + currentNode.label
            model: [
                { label: "src", expanded: true, children: [
                    { label: "main.cpp" },
                    { label: "widgets", children: [
                        { label: "label.cpp" },
                        { label: "tree.cpp" }
                    ] }
                ] },
                { label: "docs", children: [ { label: "README.md" } ] }
            ]
        }

        Label { id: chosen; text: "Opened: -"; fg: 0x888888 }
        Label { text: "press Ctrl-C to quit"; fg: 0x888888 }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 15000; running: true; onTriggered: Qt.quit() }
}
