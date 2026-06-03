import QtQml 2.15
import Tui 1.0

// Menu selector — Up/Down to highlight, Enter to select.

Screen {
    id: root
    property int selected: 0

    property var items: ["Show system info", "List directory", "Check network", "Exit"]

    Vbox {
        padding: 2

        Label { text: "Menu — Up/Down to move, Enter to select"; fg: 0x00FF00 }
        Label { text: "" }

        Repeater {
            model: root.items.length
            Label {
                property bool hl: index === root.selected
                text: (hl ? "> " : "  ") + root.items[index]
                fg: hl ? 0x00FF00 : 0xCCCCCC
            }
        }

        Label { text: "" }
        Label { text: root.items[root.selected] + " selected"; fg: 0xFFFF00 }
    }

    onKeyPressed: function(key, text) {
        if (key === Key.Up) {
            root.selected = (root.selected > 0)
                ? root.selected - 1
                : root.items.length - 1
        } else if (key === Key.Down) {
            root.selected = (root.selected + 1) % root.items.length
        } else if (key === Key.Enter) {
            console.log("Selected: " + root.items[root.selected])
            Qt.quit()
        }
    }

    onInterrupted: Qt.quit()

    Timer { interval: 15000; running: true; onTriggered: Qt.quit() }
}
