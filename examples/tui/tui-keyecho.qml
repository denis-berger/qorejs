import QtQml 2.15
import Tui 1.0

// Key echo — displays each pressed key name and modifier flags.
// Press 'q' to quit, or Ctrl-C.

Screen {
    id: root
    property string lastInfo: "press any key..."

    onKeyPressed: function(key, text) {
        var name = ""
        if (key >= 0x20 && key <= 0x7E) {
            name = "'" + lastText + "'"
        } else if (key === Key.Enter)     name = "Enter"
        else if (key === Key.Tab)         name = "Tab"
        else if (key === Key.Escape)      name = "Escape"
        else if (key === Key.Backspace)   name = "Backspace"
        else if (key === Key.Up)          name = "Up"
        else if (key === Key.Down)        name = "Down"
        else if (key === Key.Left)        name = "Left"
        else if (key === Key.Right)       name = "Right"
        else if (key === Key.Home)        name = "Home"
        else if (key === Key.End)         name = "End"
        else if (key === Key.PageUp)      name = "PageUp"
        else if (key === Key.PageDown)    name = "PageDown"
        else if (key === Key.Insert)      name = "Insert"
        else if (key === Key.Delete)      name = "Delete"
        else if (key >= Key.F1 && key <= Key.F12) name = "F" + (key - Key.F1 + 1)
        else                              name = "0x" + key.toString(16)

        var mods = []
        if (lastModifiers & Mod.Ctrl)  mods.push("Ctrl")
        if (lastModifiers & Mod.Shift) mods.push("Shift")
        if (lastModifiers & Mod.Alt)   mods.push("Alt")

        var info = name
        if (mods.length > 0) info += "  [" + mods.join("+") + "]"
        lastInfo = info

        if (key === 113) Qt.quit()  // 'q'
    }

    onInterrupted: Qt.quit()

    Vbox {
        padding: 2

        Label { text: "Key Echo"; fg: 0x00FF00 }
        Label { text: "" }
        Label { text: root.lastInfo; fg: 0xFFFF00 }
        Label { text: "" }
        Label { text: "press 'q' to quit"; fg: 0x888888 }
    }

    Timer { interval: 10000; running: true; onTriggered: Qt.quit() }
}
