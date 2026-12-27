import QtQml
import Tui

// Todo list — Input + Button + Repeater. Type a task, Enter or click Add.

Screen {
    id: root
    property var items: []          // [{ id, text }]: the Repeater tells the rows apart by `id`
    property int nextId: 1

    Vbox {
        padding: 2

        Label { text: "Todo List"; fg: 0x00FF00 }
        Label { text: "" }

        Hbox {
            spacing: 1

            Input {
                id: inp
                placeholderText: "new task..."
                Tui.fillWidth: true
                focus: true
                onAccepted: root.addItem()
            }

            Button {
                text: "Add"
                focus: true
                onClicked: root.addItem()
            }
        }

        Label { text: "" }

        Repeater {
            model: root.items
            keyField: "id"
            delegate: Label {
                text: "  " + (index + 1) + ". " + modelData.text
                fg: 0xCCCCCC
            }
        }

        Label { text: "" }
        Label { text: root.items.length + " item(s) — Ctrl-C to quit"; fg: 0x888888 }
    }

    function addItem() {
        if (inp.text.length === 0) return;
        // A new array: push() on the old one would notify nothing.
        root.items = root.items.concat({ id: root.nextId++, text: inp.text });
        inp.text = "";
    }

    onInterrupted: Qt.quit()
    Timer { interval: 60000; running: true; onTriggered: Qt.quit() }
}
