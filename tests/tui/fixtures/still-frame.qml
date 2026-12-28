import QtQml
import Tui

// For test-tui-still-frame.js: a page that is hidden and changes, a text and an input.
Screen {
    property alias hidden: hidden.value
    property alias shown: shown.text
    Vbox {
        Tui.fillWidth: true
        Label { id: shown; text: "one" }
        Input { text: "abc"; focus: true; Tui.preferredWidth: 10 }
        Stack {
            currentIndex: 0
            Label { text: "first page" }
            Progress { id: hidden; Tui.fillWidth: true; showPercent: true }
        }
    }
}
