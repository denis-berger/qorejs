import QtQml 2.15
import Tui 1.0

// Tabbed panel — Stack shows one child at a time, buttons switch tabs.

Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 1

        // Tab bar
        Hbox {
            spacing: 1

            Button { text: "Info";   focus: true; onClicked: stack.currentIndex = 0 }
            Button { text: "List";   focus: true; onClicked: stack.currentIndex = 1 }
            Button { text: "Status"; focus: true; onClicked: stack.currentIndex = 2 }
        }

        Stack {
            id: stack
            Tui.fillWidth: true
            Tui.fillHeight: true

            Vbox {
                padding: 1
                Label { text: "Info Panel"; fg: 0x00CC00 }
                Label { text: "" }
                Label { text: "Use Tab to switch focus between buttons." }
                Label { text: "Press Enter or Space to activate a tab." }
            }

            Vbox {
                padding: 1
                Label { text: "List Panel"; fg: 0xCCCC00 }
                List {
                    Tui.fillWidth: true
                    Tui.fillHeight: true
                    model: ["Item A", "Item B", "Item C", "Item D"]
                    focus: true
                }
            }

            Vbox {
                padding: 1
                Label { text: "Status Panel"; fg: 0x00CCCC }
                Label { text: "" }
                Label { text: "Progress:" }
                Progress {
                    Tui.fillWidth: true
                    value: 0.65
                    showPercent: true
                }
                Label { text: "" }
                Spinner { running: true }
            }
        }

        Label {
            Tui.fillWidth: true
            fg: 0x888888
            text: "Tab: " + stack.currentIndex + " | Ctrl-C to quit"
        }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 120000; running: true; onTriggered: Qt.quit() }
}
