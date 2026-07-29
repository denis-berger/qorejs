import QtQml
import Tui

// Modal fixture for tests/tui/test-repl-modal.sh — the shape `tui.open()`
// expects: an ordinary Tui document that declares `done(var result)`, funnels
// every close path through one emitter, and NEVER calls Qt.quit() (that would
// end the REPL hosting it, not the modal).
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
