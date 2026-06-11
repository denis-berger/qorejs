#!/usr/bin/env qorejs
// Centered label — demonstrates Vbox alignment properties.
// justifyContent: Tui.JustifyCenter centers on the main axis,
// alignItems: Tui.AlignCenter on the cross axis.
import QtQml
import Tui

Screen {
    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        justifyContent: Tui.JustifyCenter
        alignItems: Tui.AlignCenter

        Label {
            text: "  Hello from qorejs TUI!  "
            fg: 0x00FF00
        }
    }

    // Auto-exit after 3 s. Qt.quit() + a declarative Timer are portable across
    // hosts (qorejs and the bare qoreml/qml tool); the qorejs timer/quit globals
    // are not.
    Timer { interval: 3000; running: true; repeat: false; onTriggered: Qt.quit() }
}
