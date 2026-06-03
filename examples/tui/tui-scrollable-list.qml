import QtQml 2.15
import Tui 1.0

// Scrollable list: more items than fit on screen, Up/Down shifts a view window.

Screen {
    id: root
    property int cursor: 0
    property int offset: 0
    property int pageSize: 10

    property var items: [
        "Alice", "Bob", "Charlie", "Diana", "Eve",
        "Frank", "Grace", "Hank", "Iris", "Jack",
        "Karen", "Leo", "Mona", "Nick", "Olive",
        "Paul", "Quinn", "Rose", "Steve", "Tina"
    ]

    Vbox {
        padding: 1

        Label { text: "Scrollable List (" + root.items.length + " items)"; fg: 0x00FF00 }
        Label { text: "" }

        Repeater {
            model: root.pageSize
            Label {
                property int itemIndex: root.offset + index
                property bool visible_: itemIndex < root.items.length
                property bool selected: itemIndex === root.cursor
                text: visible_
                    ? (selected ? "> " : "  ") + (itemIndex + 1) + ". " + root.items[itemIndex]
                    : ""
                fg: selected ? 0x00FF00 : 0xCCCCCC
            }
        }

        Label { text: "" }
        Label {
            text: (root.offset + 1) + "-" +
                  Math.min(root.offset + root.pageSize, root.items.length) +
                  " of " + root.items.length +
                  "  |  Up/Down to navigate, Enter to select"
            fg: 0x888888
        }
    }

    onKeyPressed: function(key, text) {
        if (key === Key.Up && root.cursor > 0) {
            root.cursor--
            if (root.cursor < root.offset)
                root.offset = root.cursor
        } else if (key === Key.Down && root.cursor < root.items.length - 1) {
            root.cursor++
            if (root.cursor >= root.offset + root.pageSize)
                root.offset = root.cursor - root.pageSize + 1
        } else if (key === Key.PageUp) {
            root.cursor = Math.max(0, root.cursor - root.pageSize)
            root.offset = Math.max(0, root.offset - root.pageSize)
        } else if (key === Key.PageDown) {
            root.cursor = Math.min(root.items.length - 1, root.cursor + root.pageSize)
            root.offset = Math.min(root.items.length - root.pageSize, root.offset + root.pageSize)
            if (root.offset < 0) root.offset = 0
        } else if (key === Key.Enter) {
            console.log("Selected: " + root.items[root.cursor])
            Qt.quit()
        }
    }

    onInterrupted: Qt.quit()

    Timer { interval: 30000; running: true; onTriggered: Qt.quit() }
}
