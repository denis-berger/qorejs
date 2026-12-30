import QtQml
import Tui

// For terminal-vt-check.js: a Terminal, `vt`, on a screen of 80x24, that also gets Ctrl-C.
Screen {
    id: root
    property var vt: term
    interceptCtrlC: false

    Terminal {
        id: term
        focus: true
        Tui.fillWidth: true
        Tui.fillHeight: true
        scrollback: 200
    }
}
