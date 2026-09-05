import QtQml
import Tui

// The RTT terminal ITSELF — status bar + shell emulator pane — as a plain Tui
// item, with no opinion about who owns the terminal. Two hosts embed it:
//
//   examples/rtt-tui.qml   an InlineRegion at the bottom of the terminal
//                          (the `rtt tui` verb from a shell)
//   lib/cli-tui.qml        as a MODAL over the CLI's own region, fullscreen
//                          (the `tui` verb typed at the modal rtt shell)
//
// The file is CapitalCase because QML resolves it as a type (RttShell) from the
// directory of its host document; a kebab-case name could only be loaded by URL.
//
// That split is the whole reason this file exists: a second InlineRegion in one
// process is refused by the one-controlling-terminal guard, so the modal path
// cannot reuse rtt-tui.qml. What differs between the hosts is only where the
// device's LOG stream goes, which is `logSink` — any object with a log(text)
// method, or null to drop it.
//
// Modal contract (see lib/cli-tui.qml): `signal done(var result)`, one close
// funnel, never Qt.quit(). Standalone, the wrapper turns done into Qt.exit(0).
Vbox {
    id: shell

    // Injected by examples/rtt-cli.js's tui verb (both hosts).
    property var session: null
    property var logChannel: null
    property var shellChannel: null
    property string mode: "split"        // "split" | "mix" | "both"
    property int scrollbackRows: 1000    // pane history (mix/both)

    // Where "split"/"both" log text goes — the host's scrollback. Null drops it
    // (the modal host degrades split and both to mix rather than buffering
    // them invisibly — while fullscreen, log() holds lines for the flip back).
    property var logSink: null

    // The device shell must receive Ctrl-C; the hint says what this host's
    // Ctrl-D does (standalone: quit; modal over the CLI: return to the prompt).
    property string quitHint: "[Ctrl-D quit]"

    // The device shell must receive Ctrl-C; app exit is Ctrl-D. The host applies
    // this to its terminal while this document is up.
    property bool interceptCtrlC: false

    signal done(var result)

    Tui.fillWidth: true
    Tui.fillHeight: true

    Component.onCompleted: shell.wire()

    // The channel/session -> term connections made by wire(), disconnected in
    // Component.onDestruction. The senders (the session's channel objects, the
    // session) outlive this document in the modal host — the CLI keeps the
    // session across a Ctrl-D — and Qt does NOT drop a connection to a plain JS
    // closure when the document that captured it dies, so without this every
    // later device line would dispatch a dead closure (a TypeError per line,
    // stacking with each open). Same pattern as rtt-cli.js's exec/tap verbs.
    property var wireConns: null

    function emitLog(text) {
        if (shell.logSink)
            shell.logSink.log(text);
        else
            term.write(text);   // no scrollback to write to — the pane is the surface
    }

    // Wire the channels once the UI exists. Branch on mode:
    //   split: shell bytes -> emulator;  log text (ANSI intact) -> host scrollback;
    //          keystrokes -> device down channel. No local echo (device echoes).
    //   mix:   both channels -> emulator; keystrokes -> device down channel.
    function wire() {
        if (!shell.shellChannel)
            return;

        var conns = {};

        // Shell stream -> emulator (ANSI rendered, not stripped). textReceived is
        // the channel's UTF-8-complete reassembly; the emulator decodes it.
        conns.shellText = function (text) { term.write(text); };
        shell.shellChannel.textReceived.connect(conns.shellText);

        if (shell.logChannel) {
            // Where the log goes is the whole difference between the modes:
            //   split — host scrollback only (unlimited history, stable prompt)
            //   mix   — the emulator only (chronological against your commands,
            //           but capped at `scrollback` rows and gone at quit)
            //   both  — each of the above, so you read chronology live in the
            //           pane AND still have the full history after quitting.
            // ANSI is left intact on the logSink path: the host terminal
            // interprets it, so colours render for free.
            var toPane = (shell.mode === "mix" || shell.mode === "both");
            var toScrollback = (shell.mode === "split" || shell.mode === "both");
            conns.logText = function (text) {
                if (toPane)
                    term.write(text);
                if (toScrollback)
                    shell.emitLog(text);
            };
            shell.logChannel.textReceived.connect(conns.logText);
        }

        // Keystrokes out -> device down channel. inputReceived carries the
        // re-encoded bytes; write() accepts a string or an ArrayBuffer. (No
        // bookkeeping needed: the sender is `term`, a child of THIS document,
        // so the connection dies with it.)
        term.inputReceived.connect(function (bytes) { shell.shellChannel.write(bytes); });

        if (shell.session) {
            conns.sessionError =
                function (msg) { shell.emitLog("[link lost] " + msg + "\n"); };
            conns.sessionWarning =
                function (msg) { shell.emitLog("[warning] " + msg + "\n"); };
            shell.session.error.connect(conns.sessionError);
            shell.session.warning.connect(conns.sessionWarning);
        }

        shell.wireConns = conns;
    }

    Component.onDestruction: {
        var c = shell.wireConns;
        if (!c)
            return;
        if (c.shellText) shell.shellChannel.textReceived.disconnect(c.shellText);
        if (c.logText && shell.logChannel)
            shell.logChannel.textReceived.disconnect(c.logText);
        if (c.sessionError && shell.session)
            shell.session.error.disconnect(c.sessionError);
        if (c.sessionWarning && shell.session)
            shell.session.warning.disconnect(c.sessionWarning);
        shell.wireConns = null;
    }

    // Called by whichever host owns the terminal, after item dispatch — the
    // Terminal has already forwarded the byte to the device by then, which is
    // why quitting on Ctrl-D costs the device one harmless EOT.
    function hostKeyPressed(key, text) {
        if (key === 0x04)
            shell.done("");
    }

    // --- status bar ---------------------------------------------------------
    Label {
        Tui.fillWidth: true
        height: 1
        fg: 0x000000
        bg: shell.session && shell.session.connected ? 0x00CCCC : 0xCC5500
        text: {
            if (!shell.session)
                return " rtt — no session ";
            var where = shell.session.description;
            var state = shell.session.connected ? "connected" : "disconnected";
            var s = " rtt " + state + "  " + shell.mode
                + (where.length ? "  " + where : "");
            if (!shell.session.connected && shell.session.errorString.length)
                s += "  — " + shell.session.errorString;
            return s + "   " + shell.quitHint + " ";
        }
    }

    // --- shell pane (real terminal emulation) -------------------------------
    Terminal {
        id: term
        focus: true
        Tui.fillWidth: true
        Tui.flexGrow: 1
        scrollback: shell.scrollbackRows
    }
}
