import QtQml
import Tui

// The RTT terminal: a status bar and a Terminal for the shell of the device. A plain item with
// two hosts, as a process can have only one InlineRegion:
//
//   examples/rtt-tui.qml   a region at the bottom of the terminal
//   lib/cli-tui.qml        a full-screen modal over the prompt of the rtt shell
//
// They differ in where the log of the device goes: `logSink`, an object with log(text), or null.
// As a modal it emits done(result), once, and never calls Qt.quit().
Vbox {
    id: shell

    // From the `tui` verb of rtt-cli.js.
    property var session: null
    property var logChannel: null
    property var shellChannel: null
    property string mode: "split"        // "split" | "mix" | "both"
    property int scrollbackRows: 1000    // pane history (mix/both)

    // For the log in "split" and "both". The modal has none, and uses "mix" for both.
    property var logSink: null

    // What Ctrl-D does with this host.
    property string quitHint: "[Ctrl-D quit]"

    // Ctrl-C is for the shell of the device.
    property bool interceptCtrlC: false

    signal done(var result)

    Tui.fillWidth: true
    Tui.fillHeight: true

    Component.onCompleted: shell.wire()

    // What wire() connected to the channels and the session. They live on in the modal host, and Qt
    // keeps a connection to a closure whose document is gone: a TypeError for every line of the
    // device, one more with each time it is opened.
    property var wireConns: null

    function emitLog(text) {
        if (shell.logSink)
            shell.logSink.log(text);
        else
            term.write(text);   // no scrollback to write to — the pane is the surface
    }

    // split: the shell in the Terminal, the log in logSink
    // mix:   both in the Terminal, up to `scrollback` rows, gone at the end
    // both:  the log in both places
    // The device echoes what is typed.
    function wire() {
        if (!shell.shellChannel)
            return;

        var conns = {};

        // Whole characters, with the escape sequences.
        conns.shellText = function (text) { term.write(text); };
        shell.shellChannel.textReceived.connect(conns.shellText);

        if (shell.logChannel) {
            // The escape sequences stay in: the terminal of the host shows the colours.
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

        // `term` is of this document: the connection goes with it.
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

    // From the host, after the items: the device has the Ctrl-D as well, which does no harm.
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
