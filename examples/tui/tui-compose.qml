#!/usr/bin/env qorejs
// Items inside of a widget:
//
//   qorejs examples/tui/tui-compose.qml
//
// A widget is a container, and what it draws is its first child. So `Button { Spinner {} }` has a
// spinner beside its text, and is a button as before. With `flexDirection: Tui.Column` the
// children go below, with x and y anywhere, also on top. To put something inside of the
// brackets takes a Skin (tui-skin.qml).

import QtQml
import Tui

Screen {
    id: root
    mouseMode: Screen.Implicit

    property int clicks: 0

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 1
        spacing: 1

        Label { text: "  Composition: children placed inside a widget flow beside its chrome." }
        Label { text: "  Clicks: " + root.clicks }

        Hbox {
            spacing: 2
            padding: 1

            Button {
                id: workBtn
                text: "Working"
                focus: true
                onClicked: root.clicks++
                Spinner { style: Spinner.Dots; running: true }
            }

            Button {
                text: "Inbox"
                focus: true
                onClicked: root.clicks++
                Label { text: " [9]"; fg: 0xffcc00 }
            }
        }

        Label { text: "  The buttons still click (Enter/Space) — composition adds visuals, not new types." }

        Label { text: "  Layout knobs — children go beside, over, or wherever you position them:" }

        Hbox {
            spacing: 2
            padding: 1

            // Beside it, the default.
            Button {
                text: "Beside"
                focus: true
                onClicked: root.clicks++
                Label { text: " ←me"; fg: 0x88ccff }
            }

            // Below it.
            Button {
                text: "Stacked"
                focus: true
                flexDirection: Tui.Column
                onClicked: root.clicks++
                Label { text: "↑ above"; fg: 0x88ccff }
            }

            // On top of it.
            Button {
                text: "Overlap"
                focus: true
                onClicked: root.clicks++
                Label { text: "!"; x: 2; y: 0; fg: 0xff5555 }   // lands on the chrome
            }
        }

        Label { text: "  Ctrl-C to quit." }
    }
}
