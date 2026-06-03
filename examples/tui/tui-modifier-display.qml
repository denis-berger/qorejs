import QtQml 2.15
import Tui 1.0

// Modifier display: shows which modifiers accompanied the last keypress.
// Terminals have no press/release events — modifiers are only reported
// together with another key (Ctrl+A, Alt+X, Shift+Up, etc.).
// Shift on printable keys is inferred from the character (uppercase/symbol).

Screen {
    id: root
    property string keyName: "-"
    property bool hasCtrl: false
    property bool hasShift: false
    property bool hasAlt: false

    Vbox {
        padding: 2

        Label { text: "Modifier Display"; fg: 0x00FF00 }
        Label { text: "" }
        Label { text: "Key: " + root.keyName; fg: 0xFFFF00 }
        Label { text: "" }

        Hbox {
            Label {
                text: " Ctrl "
                fg: root.hasCtrl ? 0x000000 : 0x888888
                bg: root.hasCtrl ? 0x00AA00 : -1
            }
            Label { text: " " }
            Label {
                text: " Shift "
                fg: root.hasShift ? 0x000000 : 0x888888
                bg: root.hasShift ? 0xAAAA00 : -1
            }
            Label { text: " " }
            Label {
                text: " Alt "
                fg: root.hasAlt ? 0x000000 : 0x888888
                bg: root.hasAlt ? 0x0000AA : -1
            }
        }

        Label { text: "" }
        Label { text: "try: Ctrl+X, Alt+X, Shift+Up, 'A' (Shift inferred)"; fg: 0x888888 }
        Label { text: "press 'q' to quit"; fg: 0x888888 }
    }

    onKeyPressed: function(key, text) {
        if (key === 113 && !(lastModifiers & Mod.Ctrl) && !(lastModifiers & Mod.Alt))
            Qt.quit()

        root.hasCtrl  = !!(lastModifiers & Mod.Ctrl)
        root.hasShift = !!(lastModifiers & Mod.Shift)
        root.hasAlt   = !!(lastModifiers & Mod.Alt)

        if (key >= 0x20 && key <= 0x7E)
            root.keyName = "'" + lastText + "'"
        else if (key === Key.Enter)     root.keyName = "Enter"
        else if (key === Key.Tab)       root.keyName = "Tab"
        else if (key === Key.Escape)    root.keyName = "Escape"
        else if (key === Key.Backspace) root.keyName = "Backspace"
        else if (key === Key.Up)        root.keyName = "Up"
        else if (key === Key.Down)      root.keyName = "Down"
        else if (key === Key.Left)      root.keyName = "Left"
        else if (key === Key.Right)     root.keyName = "Right"
        else if (key >= Key.F1 && key <= Key.F12)
            root.keyName = "F" + (key - Key.F1 + 1)
        else
            root.keyName = "0x" + key.toString(16)
    }

    onInterrupted: Qt.quit()

    Timer { interval: 30000; running: true; onTriggered: Qt.quit() }
}
