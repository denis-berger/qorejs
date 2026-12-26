import QtQml
import Tui

// For test-tui-key-parser.js: names what arrives, "Ctrl+Up", "a", "press0", "wheel1".
Screen {
    id: s
    interceptCtrlC: false
    mouseMode: Screen.Explicit
    mouseEnabled: true

    signal key(string name)
    property alias inputText: input.text
    property alias editText: edit.text
    property bool texts: false

    readonly property var names: ["Escape", "Tab", "Backspace", "Enter", "Insert", "Delete", "Home",
        "End", "PageUp", "PageDown", "Up", "Down", "Left", "Right", "F1", "F2", "F3", "F4", "F5",
        "F6", "F7", "F8", "F9", "F10", "F11", "F12"]

    onKeyPressed: (key, text) => {
        let name = text
        for (const n of names)
            if (Key[n] === key) name = n
        if (key === Key.Null) name = "Space"
        const m = lastModifiers
        s.key((m & Mod.Ctrl ? "Ctrl+" : "") + (m & Mod.Shift ? "Shift+" : "")
              + (m & Mod.Alt ? "Alt+" : "") + name)
    }
    onWheel: (e) => s.key("wheel" + e.wheelDelta)
    onPressed: (e) => s.key("press" + e.button)

    Input { id: input; visible: s.texts; focus: s.texts; width: 30 }
    TextEdit { id: edit; visible: s.texts; focus: s.texts; width: 30; height: 3 }
}
