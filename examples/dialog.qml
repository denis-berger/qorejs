// A dialog for a script or another document (tui-dialog.js). Whoever makes it sets `question`,
// waits for `done(result)`, true or false, and destroys it, which gives the terminal back.
//
// It never calls Qt.quit(), which would end the script. OK, Cancel, Esc and a click beside it all
// end in Popup.onClosed, so there is one `done`.
import QtQml
import Tui

Screen {
    id: root
    mouseMode: Screen.Implicit

    property string question: "Are you sure?"
    signal done(var result)

    // What onClosed reports: Esc and a click beside it are "cancelled".
    property bool _result: false

    Popup {
        id: dialog
        open: true
        width: 44
        height: 7
        border: true
        borderTitle: "Confirm"
        modal: true
        dim: true
        closeOnEscape: true
        closeOnClickOutside: true

        onClosed: root.done(root._result)

        Vbox {
            Tui.fillWidth: true
            Tui.fillHeight: true
            spacing: 1

            Label { text: root.question }

            Hbox {
                spacing: 2
                justifyContent: Tui.JustifyCenter

                Button {
                    text: "OK"
                    focus: true
                    onClicked: { root._result = true;  dialog.open = false }
                }
                Button {
                    text: "Cancel"
                    focus: true
                    onClicked: { root._result = false; dialog.open = false }
                }
            }
        }
    }
}
