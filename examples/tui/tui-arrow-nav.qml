import QtQml
import Tui

// The arrow keys move the focus to the next item in that direction, Tab to the next in the document.
//
//   qorejs examples/tui/tui-arrow-nav.qml

Screen {
    id: root

    Vbox {
        padding: 2
        spacing: 1

        Label { text: "Arrow-key focus navigation"; fg: 0x00FF00 }
        Label { text: "Move with ↑ ↓ ← → · Tab cycles · 'q' quits"; fg: 0x888888 }
        Label { text: "" }

        Grid {
            columns: 3
            spacing: 1

            Button { text: "New";    focus: true }
            Button { text: "Open";   focus: true }
            Button { text: "Save";   focus: true }
            Button { text: "Cut";    focus: true }
            Button { text: "Copy";   focus: true }
            Button { text: "Paste";  focus: true }
            Button { text: "Undo";   focus: true }
            Button { text: "Redo";   focus: true }
            Button { text: "Quit";   focus: true; onClicked: Qt.quit() }
        }

        Label { text: "" }

        // An Input takes Left and Right for its cursor: Tab leaves it.
        Hbox {
            spacing: 1
            Label { text: "Filter:" }
            Input { focus: true; placeholderText: "type here…"; Tui.fillWidth: true }
        }
    }

    onKeyPressed: function(key, text) {
        if (key === 113) Qt.quit()   // 'q'
    }

    onInterrupted: Qt.quit()
}
