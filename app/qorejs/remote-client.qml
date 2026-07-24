import QtQml
import Tui
import Qore.Network  // TcpSocket {} — host-portable network plugin

// qorejs `--remote-ui host:port` client — embedded (qrc:/qorejs/remote-client.qml),
// driven by runRemoteUi() in remote-mode.cpp. Connects a TcpSocket to a remote
// Tui host (`qorejs --serve app.qml`), sends the §7.1 control handshake (local
// cols/rows + tier), renders the remote's ANSI to THIS terminal verbatim, and
// forwards local keystrokes back as framed control messages — so a human drives
// the remote Screen from here. (The interactive half of the remote seam; see
// serve-host.js for the server.)
//
// LocalTerminal owns the raw termios + alt-screen + crash-safe restore; the
// remote's own ?1049h/?1049l are then redundant. SIGWINCH resizes the remote
// in-band. Ctrl-C is forwarded as a keystroke (not a local signal) — press the
// remote's quit key (typically q) or close the window to quit cleanly.
//
// main.cpp splits the host:port token into argv[1] = host, argv[2] = port.

QtObject {
    id: root
    property LocalTerminal term: LocalTerminal {}
    property TcpSocket sock: TcpSocket {}
    property bool connected: false
    property string host: (argv.length > 1) ? argv[1] : "127.0.0.1"
    property int port: (argv.length > 2) ? parseInt(argv[2]) : 0

    Component.onCompleted: {
        if (!port) {
            console.error("usage: qorejs --remote-ui <host:port>")
            Qt.exit(1); return       // Qt.exit is deferred (quirk #7) — stop here
        }
        if (!term.isInteractive()) {
            console.error("not a tty — run this in a real terminal")
            Qt.exit(1); return
        }

        // local keystrokes -> framed KEYS (binary-safe via term.frame)
        term.input.connect(function (b) { sock.write(term.frame(0x01, b)) })
        // SIGWINCH -> framed RESIZE
        term.resized.connect(function (c, r) {
            sock.write(term.frame(0x02, JSON.stringify({ cols: c, rows: r })))
        })
        // remote ANSI -> local terminal, verbatim
        sock.readyRead.connect(function () { term.write(sock.readAll()) })

        // handshake on connect: advertise local size + caps
        sock.connected.connect(function () {
            root.connected = true
            var hs = JSON.stringify({ cols: term.cols(), rows: term.rows(), tier: "truecolor" })
            sock.write(term.frame(0x03, hs))
        })
        // remote gone (its Screen tore down, or the host exited) -> restore + quit
        sock.disconnected.connect(function () {
            term.stop()
            console.error("\ndisconnected — terminal restored")
            Qt.exit(0)
        })

        term.start()                              // grab the local terminal (raw + alt-screen)
        sock.connectToHost(host, port)
        connectWatchdog.start()
    }

    // Fail fast if the host isn't reachable (avoid hanging in raw mode).
    property Timer connectWatchdog: Timer {
        interval: 3000; repeat: false
        onTriggered: {
            if (!root.connected) {
                term.stop()
                console.error("could not connect to " + root.host + ":" + root.port)
                Qt.exit(1)
            }
        }
    }
}
