import QtQml
import Tui

// Headless host for terminal-vt-check.js: a Screen whose only child is a
// Terminal filling the 80x24 BufferAnsiTty, with the Terminal exposed as `vt`
// so the driver can write() bytes, read cellAt(), and capture inputReceived.
// interceptCtrlC is off so the Ctrl-C passthrough path is exercisable.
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
