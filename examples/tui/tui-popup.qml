import QtQml 2.15
import Tui 1.0

// Modal dialog demo: a button opens a centered Popup that dims the background,
// captures focus and blocks input behind it.  Esc or Cancel closes it; OK
// closes it and records the choice.  Tab moves between the dialog's buttons.

Screen {
    id: root
    mouseMode: Screen.Implicit   // click buttons / outside the dialog

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 1
        spacing: 1

        Label { text: "Popup demo"; fg: 0x00CCCC }
        Label { text: "Last action: " + root.lastAction; fg: 0x888888 }

        Button {
            text: "Delete file…"
            focus: true
            onClicked: confirm.open = true
        }

        Label {
            Tui.fillWidth: true
            fg: 0x888888
            text: "Enter/Space: open dialog · Tab: switch · Esc: cancel · Ctrl-C: quit"
        }
    }

    property string lastAction: "(none)"

    Popup {
        id: confirm
        width: 40
        height: 7
        border: true
        borderTitle: "Confirm"
        dim: true
        modal: true
        closeOnEscape: true
        closeOnClickOutside: true

        Vbox {
            Tui.fillWidth: true
            Tui.fillHeight: true
            spacing: 1

            Label { text: "Delete the file? This cannot be undone." }

            Hbox {
                spacing: 2
                justifyContent: 6   // YGJustifyCenter

                Button {
                    text: "OK"
                    focus: true
                    onClicked: { root.lastAction = "deleted"; confirm.open = false }
                }
                Button {
                    text: "Cancel"
                    focus: true
                    onClicked: { root.lastAction = "cancelled"; confirm.open = false }
                }
            }
        }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 120000; running: true; onTriggered: Qt.quit() }
}
