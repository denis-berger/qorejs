import QtQml
import Tui

// SEGGER RTT terminal (plans/done/022-rtt-terminal.md): the log of a device and its shell. The `tui`
// verb of rtt-cli.js starts it.
//
// A region at the bottom of the terminal, not the full screen. The log goes into the scrollback above
// it, with its colours. The shell is the region: a Terminal that sends each key to the device, which
// edits and echoes.
//
// mode "mix" has both in the Terminal, in the order they come, but only `scrollbackRows` of it.
// "both" has the log in the scrollback, too, where it stays after the end.
//
// RttShell.qml is the terminal itself; its other host is lib/cli-tui.qml.
InlineRegion {
    id: root

    // From the `tui` verb.
    property var session: null
    property var logChannel: null
    property var shellChannel: null
    property string mode: "split"        // "split" | "mix" | "both"
    property int shellRowsHint: 0        // 0 = auto (~1/3 of the terminal)
    property int scrollbackRows: 1000    // pane history (mix/both)

    // Ctrl-C is for the shell of the device; Ctrl-D ends this.
    interceptCtrlC: shell.interceptCtrlC

    // A third of the terminal, and the status bar.
    regionHeight: (shellRowsHint > 0 ? shellRowsHint : Math.max(8, Math.floor(root.rows / 3))) + 1

    onKeyPressed: (key, text) => shell.hostKeyPressed(key, text)

    RttShell {
        id: shell
        session: root.session
        logChannel: root.logChannel
        shellChannel: root.shellChannel
        mode: root.mode
        scrollbackRows: root.scrollbackRows
        logSink: root            // InlineRegion.log() — the real scrollback
        onDone: Qt.exit(0)
    }
}
