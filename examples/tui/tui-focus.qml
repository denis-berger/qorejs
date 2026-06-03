import QtQml 2.15
import Tui 1.0

// Focus navigation — 3 focusable items. Tab / Shift-Tab to cycle.
// The active item shows a ">" prefix and green color.

Screen {
    id: root

    Vbox {
        padding: 2

        Label { text: "Focus Demo — Tab / Shift-Tab to navigate"; fg: 0x00FF00 }
        Label { text: "" }

        Item {
            id: fi1
            focus: true
            Label {
                property bool active: fi1.activeFocus
                text: (active ? "> " : "  ") + "First item"
                fg: active ? 0x00FF00 : 0xCCCCCC
            }
        }
        Item {
            id: fi2
            focus: true
            Label {
                property bool active: fi2.activeFocus
                text: (active ? "> " : "  ") + "Second item"
                fg: active ? 0x00FF00 : 0xCCCCCC
            }
        }
        Item {
            id: fi3
            focus: true
            Label {
                property bool active: fi3.activeFocus
                text: (active ? "> " : "  ") + "Third item"
                fg: active ? 0x00FF00 : 0xCCCCCC
            }
        }

        Label { text: "" }
        Label { text: "press 'q' to quit"; fg: 0x888888 }
    }

    onKeyPressed: function(key, text) {
        if (key === 113) Qt.quit()
    }

    onInterrupted: Qt.quit()

    Timer { interval: 10000; running: true; onTriggered: Qt.quit() }
}
