// C++ widgets rendered through the TuiQml DefaultSkin. The leaf skins (Label/
// Button here) read the host widget through `host` and paint its chrome — the
// appearance-delegate model that is the TuiQml module's role now (it is the
// default skin, not a parallel standalone widget set).
//
//   qorejs examples/tui/tui-qml-widgets.qml
//
// Tab to move between buttons, Enter/Space (or click) to activate, Ctrl-C quit.
import QtQml
import Tui
import TuiQml as Q

Screen {
    id: root
    skin: Q.DefaultSkin {}
    mouseMode: Screen.Implicit

    Vbox {
        padding: 1
        spacing: 1

        Label { text: "C++ widgets via the TuiQml default skin"; fg: 0x00FF00 }
        Label { id: status; text: "Tab to navigate, Enter/Space to click" }

        Hbox {
            spacing: 2
            Button {
                text: "OK"
                focus: true
                onClicked: status.text = "OK clicked"
            }
            Button {
                text: "Cancel"
                focus: true
                onClicked: status.text = "Cancel clicked"
            }
            Button {
                text: "Quit"
                focus: true
                onClicked: Qt.quit()
            }
        }

        Label { text: "press Ctrl-C to quit"; fg: 0x888888 }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 30000; running: true; onTriggered: Qt.quit() }
}
