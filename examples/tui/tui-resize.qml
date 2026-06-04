#!/usr/bin/env qorejs
// Resize the terminal window to see the dimensions update live.
// Demonstrates: Screen.columns/rows properties, resized signal.
import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    property int resizeCount: 0

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        justifyContent: 1  // YGJustifyCenter
        alignItems: 2      // YGAlignCenter

        Label {
            text: root.columns + " x " + root.rows
            fg: 0x00FF88
        }
        Label {
            text: root.resizeCount > 0
                ? "Resized " + root.resizeCount + " time" + (root.resizeCount > 1 ? "s" : "")
                : "Resize the terminal window"
            fg: 0x888888
        }
        Label {
            text: "Ctrl-C to quit"
            fg: 0x444444
        }
    }

    onResized: root.resizeCount++
}
