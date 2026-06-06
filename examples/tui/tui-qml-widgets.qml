// Experimental pure-QML widget set (TuiQml) running on the Tui C++ core.
// Label / Vbox / Hbox / Button here are 100% QML (src/tui_qml/*.qml), built on
// the base Tui Item (self-size via contentWidth/Height, draw via
// onPaintRequested) — no per-widget C++.
//
//   qorejs examples/tui/tui-qml-widgets.qml
//
// Tab to move between buttons, Enter/Space (or click) to activate, Ctrl-C quit.
import QtQml 2.15
import Tui 1.0 as T
import TuiQml 1.0

T.Screen {
    id: root

    // Enable mouse app-wide (default is None). Implicit = every widget
    // participates, so the QML Buttons' onPressed fires on click.
    mouseMode: T.Screen.Implicit

    Vbox {
        padding: 1
        spacing: 1

        Label { text: "Pure-QML widgets (TuiQml) on the Tui core"; fg: 0x00FF00 }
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
