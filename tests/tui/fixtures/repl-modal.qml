import QtQml
import Tui

// For test-repl-modal.sh, as `tui.open()` wants it: `done(var result)` however it closes, and no
// Qt.quit(), which would end the prompt.
Item {
    id: root
    focus: true
    signal done(var result)

    // The token the pty test waits for before sending a key.
    Label { text: "MODAL READY - press a/b" }
    Label { text: "(Esc cancels)" }

    onKeyPressed: function (key, text) {
        if (text === "a") { root.done("alpha"); root.acceptKey(); }
        else if (text === "b") { root.done("beta"); root.acceptKey(); }
        else if (key === Key.Escape) { root.done("cancelled"); root.acceptKey(); }
    }
}
