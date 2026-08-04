import QtQml
import Tui

// SEGGER RTT terminal (plans/done/rtt-terminal.md) — a device's log stream and
// interactive shell, reworked around a real terminal-emulator pane.
//
// NOT fullscreen: this is an InlineRegion at the bottom of the terminal. The
// device's LOG stream is written raw (ANSI intact) into the real terminal
// scrollback ABOVE the region via root.log() — so the HOST terminal renders the
// colours and Shift-PgUp looks back through the history. The SHELL is the region
// itself: a Terminal emulator that decodes the device's byte stream (colours,
// cursor moves, line redraw) and forwards every keystroke raw, so the device's
// shell does the editing and the echo. This is what `nc` to a shell feels like,
// minus the second window.
//
// --mode mix collapses the two into one emulator fed by both channels (Zephyr
// CONFIG_SHELL_LOG_BACKEND console style: logs interleave with the prompt) —
// but that trades the terminal's unlimited scrollback for the pane's capped
// ring, and a chatty device then shoves the prompt around. --mode both sends the
// log BOTH ways: interleaved in the pane for live chronology, and into the real
// scrollback so the full history survives the quit.
//
// Launched by the `tui` verb of examples/rtt-cli.js, which owns the options and
// the session.
InlineRegion {
    id: root

    // Injected by rtt-cli.js's tui verb.
    property var session: null
    property var logChannel: null
    property var shellChannel: null
    property string mode: "split"        // "split" | "mix" | "both"
    property int shellRowsHint: 0        // 0 = auto (~1/3 of the terminal)
    property int scrollbackRows: 1000    // pane history (mix/both)

    // Ctrl-C reaches the device shell instead of ending the host. App exit is
    // Ctrl-D (onKeyPressed below); the Terminal widget encodes 0x03 and forwards.
    interceptCtrlC: false

    // Shell region = ~1/3 of the terminal (or the explicit hint), +1 status row.
    regionHeight: (shellRowsHint > 0 ? shellRowsHint : Math.max(8, Math.floor(root.rows / 3))) + 1

    Component.onCompleted: root.wire()

    // Wire the channels once the UI exists. Branch on mode:
    //   split: shell bytes -> emulator;  log text (ANSI intact) -> host scrollback;
    //          keystrokes -> device down channel. No local echo (device echoes).
    //   mix:   both channels -> emulator; keystrokes -> device down channel.
    function wire() {
        if (!root.shellChannel)
            return;

        // Shell stream -> emulator (ANSI rendered, not stripped). textReceived is
        // the channel's UTF-8-complete reassembly; the emulator decodes it.
        root.shellChannel.textReceived.connect(function (text) { term.write(text); });

        if (root.logChannel) {
            // Where the log goes is the whole difference between the modes:
            //   split — host scrollback only (unlimited history, stable prompt)
            //   mix   — the emulator only (chronological against your commands,
            //           but capped at `scrollback` rows and gone at quit)
            //   both  — each of the above, so you read chronology live in the
            //           pane AND still have the full history after quitting.
            // ANSI is left intact on the root.log() path: the host terminal
            // interprets it, so colours render for free.
            var toPane = (root.mode === "mix" || root.mode === "both");
            var toScrollback = (root.mode === "split" || root.mode === "both");
            root.logChannel.textReceived.connect(function (text) {
                if (toPane)
                    term.write(text);
                if (toScrollback)
                    root.log(text);
            });
        }

        // Keystrokes out -> device down channel. inputReceived carries the
        // re-encoded bytes; write() accepts a string or an ArrayBuffer.
        term.inputReceived.connect(function (bytes) { root.shellChannel.write(bytes); });

        if (root.session) {
            root.session.error.connect(function (msg) { root.log("[link lost] " + msg + "\n"); });
            root.session.warning.connect(function (msg) { root.log("[warning] " + msg + "\n"); });
        }
    }

    onKeyPressed: (key, text) => {
        if (key === 0x04) Qt.exit(0);    // Ctrl-D quit
    }

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        // --- status bar -----------------------------------------------------
        Label {
            Tui.fillWidth: true
            height: 1
            fg: 0x000000
            bg: root.session && root.session.connected ? 0x00CCCC : 0xCC5500
            text: {
                if (!root.session)
                    return " rtt — no session ";
                var where = root.session.description;
                var state = root.session.connected ? "connected" : "disconnected";
                var s = " rtt " + state + "  " + root.mode
                    + (where.length ? "  " + where : "");
                if (!root.session.connected && root.session.errorString.length)
                    s += "  — " + root.session.errorString;
                return s + "   [Ctrl-D quit] ";
            }
        }

        // --- shell pane (real terminal emulation) ---------------------------
        Terminal {
            id: term
            focus: true
            Tui.fillWidth: true
            Tui.flexGrow: 1
            scrollback: root.scrollbackRows
        }
    }
}
