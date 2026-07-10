import QtQml
import Tui

// A fullscreen Tui Screen driven over a socket instead of the local terminal.
// The host (remote-screen.js) sets `ttyDevice` to a connected QTcpSocket; the
// Screen wraps it in a StreamTty (plans/tui-terminal-abstraction.md Slice 2), so
// every rendered frame flows out over the socket and every keystroke arrives
// back the same way. The QML element itself is transport-agnostic — it never
// mentions sockets; only `ttyDevice` differs from a local Screen.
//
// Emits `done` on 'q' (never Qt.quit — that would kill the whole host process;
// the host tears the Screen down and resumes, the "modal, then resume" pattern).
Screen {
    id: screen
    signal done()

    Label {
        markup: "[b]Hello from a [fg=#5fd7ff]remote[/] Tui Screen[/]\n\n" +
                "This frame was rendered over a socket.\n" +
                "Press [b]q[/] to disconnect."
    }

    onKeyPressed: (key, text) => { if (text === "q") done() }
}
