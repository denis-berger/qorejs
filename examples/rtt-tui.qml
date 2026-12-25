import QtQml
import Tui

// SEGGER RTT terminal (plans/done/022-rtt-terminal.md) — a device's log stream and
// interactive shell, around a real terminal-emulator pane.
//
// NOT fullscreen: this is an InlineRegion at the bottom of the terminal. The
// device's LOG stream is written raw (ANSI intact) into the real terminal
// scrollback ABOVE the region — so the HOST terminal renders the colours and
// Shift-PgUp looks back through the history. The SHELL is the region itself: a
// Terminal emulator that decodes the device's byte stream (colours, cursor
// moves, line redraw) and forwards every keystroke raw, so the device's shell
// does the editing and the echo. This is what `nc` to a shell feels like, minus
// the second window.
//
// --mode mix collapses the two into one emulator fed by both channels (Zephyr
// CONFIG_SHELL_LOG_BACKEND console style: logs interleave with the prompt) —
// but that trades the terminal's unlimited scrollback for the pane's capped
// ring, and a chatty device then shoves the prompt around. --mode both sends the
// log BOTH ways: interleaved in the pane for live chronology, and into the real
// scrollback so the full history survives the quit.
//
// The pane itself is examples/RttShell.qml — this file is only the host that
// gives it a region and a scrollback. The OTHER host is lib/cli-tui.qml, which
// runs the same document as a fullscreen modal over the rtt CLI's own prompt.
//
// Launched by the `tui` verb of examples/rtt-cli.js, which owns the options and
// the session.
InlineRegion {
    id: root

    // Injected by rtt-cli.js's tui verb, forwarded to the shell document.
    property var session: null
    property var logChannel: null
    property var shellChannel: null
    property string mode: "split"        // "split" | "mix" | "both"
    property int shellRowsHint: 0        // 0 = auto (~1/3 of the terminal)
    property int scrollbackRows: 1000    // pane history (mix/both)

    // Ctrl-C reaches the device shell instead of ending the host. App exit is
    // Ctrl-D (below); the Terminal widget encodes 0x03 and forwards.
    interceptCtrlC: shell.interceptCtrlC

    // Shell region = ~1/3 of the terminal (or the explicit hint), +1 status row.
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
