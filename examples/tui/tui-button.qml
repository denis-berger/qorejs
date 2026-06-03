import QtQml 2.15
import Tui 1.0

// Button demo — Tab to focus, Enter/Space to click.

Screen {
    id: root

    Vbox {
        padding: 2

        Label { text: "Button Demo — Tab to navigate, Enter/Space to click"; fg: 0x00FF00 }
        Label { text: "" }

        Hbox {
            spacing: 1

            Button {
                text: "OK"
                focus: true
                onClicked: { console.log("OK clicked"); exit(0) }
            }
            Button {
                text: "Cancel"
                focus: true
                onClicked: { console.log("Cancel clicked"); exit(1) }
            }
        }

        Label { text: "" }
        Label { text: "press Ctrl-C to quit"; fg: 0x888888 }
    }

    onInterrupted: exit(0)
    Timer { interval: 15000; running: true; onTriggered: exit(0) }
}
