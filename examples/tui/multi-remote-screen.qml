import QtQml
import Tui

// One Tui Screen per socket connection — the keystone of the terminal
// abstraction (plans/011-tui-terminal-abstraction.md §6): with s_active replaced by a
// registry, N Screens coexist in one process on one event loop. Each connection's
// host (multi-remote-screen.js) sets `ttyDevice` to that connection's socket and a
// `connId`; the Screen wraps the socket in a StreamTty (ownsControllingTerminal()
// == false, so it never trips the one-controlling-terminal guard) and renders
// independently. Transport-agnostic: nothing here mentions sockets.
//
// Emits `done` on 'q' (never Qt.quit — the host owns process lifetime and tears
// this one Screen down while the others keep running).
Screen {
    id: screen
    property int connId: 0
    signal done()

    Label {
        markup: "[b]Session [fg=#5fd7ff]#" + screen.connId + "[/][/]\n\n" +
                "One of several Screens served by a single process,\n" +
                "each rendering to its own socket.\n\n" +
                "Press [b]q[/] to disconnect this session."
    }

    onKeyPressed: (key, text) => { if (text === "q") done() }
}
