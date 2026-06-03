import QtQml 2.15
import Tui 1.0

// Todo list — Input + Button + Repeater. Type a task, Enter or click Add.

Screen {
    id: root
    property var items: []
    property int count: 0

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
            model: root.count
            delegate: Label {
                text: "  " + (index + 1) + ". " + root.items[index]
                fg: 0xCCCCCC
            }
        }

        Label { text: "" }
        Label { text: root.count + " item(s) — Ctrl-C to quit"; fg: 0x888888 }
    }

    function addItem() {
        if (inp.text.length === 0) return;
        var copy = root.items.slice();
        copy.push(inp.text);
        root.items = copy;
        root.count = copy.length;
        inp.text = "";
    }

    onInterrupted: Qt.quit()
    Timer { interval: 60000; running: true; onTriggered: Qt.quit() }
}
