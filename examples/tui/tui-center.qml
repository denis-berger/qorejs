#!/usr/bin/env qorejs
// Centered label — demonstrates Vbox alignment properties.
// justifyContent: 1 = Center (YGJustifyCenter)
// alignItems: 2 = Center (YGAlignCenter)
import QtQml 2.15
import Tui 1.0

Screen {
    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        justifyContent: 1  // Center
        alignItems: 2      // Center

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
