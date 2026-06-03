#!/usr/bin/env dosjs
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
            text: "  Hello from dosjs TUI!  "
            fg: 0x00FF00
        }
    }

    Component.onCompleted: {
        setTimeout(function() { exit(0); }, 3000);
    }
}
