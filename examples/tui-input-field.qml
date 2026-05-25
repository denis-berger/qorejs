import QtQml 2.15
import Tui 1.0

// Simple text input: printable keys append, Backspace deletes, Enter submits.

Screen {
    id: root
    property string value: ""

    Vbox {
        padding: 2

        Label { text: "Text Input Demo"; fg: 0x00FF00 }
        Label { text: "" }
        Label { text: "> " + root.value + "_"; fg: 0xFFFF00 }
        Label { text: "" }
        Label { text: "type text, Backspace to delete, Enter to submit"; fg: 0x888888 }
    }

    onKeyPressed: function(key) {
        if (key === Key.Enter) {
            console.log("Input: " + root.value)
            exit(0)
        } else if (key === Key.Backspace) {
            if (root.value.length > 0)
                root.value = root.value.substring(0, root.value.length - 1)
        } else if (key >= 0x20 && key <= 0x7E) {
            root.value += lastText
        }
    }

    onInterrupted: exit(0)

    Timer { interval: 30000; running: true; onTriggered: exit(0) }
}
