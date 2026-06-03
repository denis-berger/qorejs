import QtQml 2.15
import Tui 1.0

// Text input using the native Input widget.

Screen {
    id: root

    Vbox {
        padding: 2

        Label { text: "Text Input Demo"; fg: 0x00FF00 }
        Label { text: "" }

        Input {
            id: inp
            Tui.fillWidth: true
            focus: true
            placeholderText: "type here..."
            onAccepted: {
                console.log("Input: " + inp.text)
                Qt.quit()
            }
        }

        Label { text: "" }
        Label { text: "type text, Backspace to delete, Enter to submit"; fg: 0x888888 }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 30000; running: true; onTriggered: Qt.quit() }
}
