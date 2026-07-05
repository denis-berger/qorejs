// A host-driven modal dialog: a fullscreen Screen containing an already-open
// modal Popup. Instantiated from a JS (or QML) host via Qt.createComponent +
// createObject; the host awaits the `done(result)` signal, then destroys this
// object — destroying the Screen restores the terminal and frees the
// one-Screen-per-process slot, so the host can pop another dialog afterward.
//
// Contract with the host:
//  · Set the `question` property when creating (createObject(null, {question:…})).
//  · Emits `done(var result)` exactly once: true = confirmed, false = cancelled.
//  · Does NOT call Qt.quit() — that would end the host process, not just the
//    dialog. Every close path (OK / Cancel / Esc / click-outside) funnels
//    through Popup.onClosed so the host always gets exactly one `done`.
import QtQml
import Tui

Screen {
    id: root
    mouseMode: Screen.Implicit

    property string question: "Are you sure?"
    signal done(var result)

    // Pending answer; the sole completion path (onClosed) reports it. Defaults
    // to false so Esc / click-outside count as "cancelled".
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
