#!/usr/bin/env qorejs
// Resize the terminal window to see the dimensions update live.
// Demonstrates: Screen.columns/rows properties, resized signal.
import QtQml
import Tui

Screen {
    id: root
    property int resizeCount: 0

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        justifyContent: Tui.JustifyCenter
        alignItems: Tui.AlignCenter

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
