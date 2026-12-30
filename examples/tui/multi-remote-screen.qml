import QtQml
import Tui

// What multi-remote-screen.js shows to each client. It sets `ttyDevice`, the connection, and `connId`.
// "q" emits `done`: Qt.quit() would end all the others as well.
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
