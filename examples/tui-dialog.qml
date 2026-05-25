import QtQml 2.15
import Tui 1.0

// Confirmation dialog — centered box with Yes/No buttons.

Screen {
    id: root

    Vbox {
        padding: 4

        Label { text: ""; Tui.fillHeight: true }

        Vbox {
            Tui.alignSelf: "center"
            padding: 1

            Label { text: "Are you sure you want to quit?"; fg: 0xFFFF00 }
            Label { text: "" }

            Hbox {
                spacing: 2
                Tui.alignSelf: "center"

                Button {
                    text: "Yes"
                    focus: true
                    onClicked: { console.log("Confirmed"); exit(0) }
                }
                Button {
                    text: "No"
                    focus: true
                    onClicked: { console.log("Cancelled"); exit(1) }
                }
            }
        }

        Label { text: ""; Tui.fillHeight: true }
        Label { text: "Tab to switch, Enter/Space to select"; fg: 0x888888 }
    }

    onInterrupted: exit(0)
    Timer { interval: 15000; running: true; onTriggered: exit(0) }
}
