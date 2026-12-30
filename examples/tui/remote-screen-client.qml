import QtQml
import Tui
import Qore.Network  // TcpSocket {} — host-portable network plugin

// Shows a Screen from elsewhere, the other half of examples/remote-screen.js:
//
//   qorejs examples/remote-screen.js --serve
//   qorejs examples/tui/remote-screen-client.qml 127.0.0.1 <port>
//
// LocalTerminal has the terminal and gives it back. Keys go out in frames, Ctrl-C too: q ends it.

QtObject {
    id: root
    property LocalTerminal term: LocalTerminal {}
    property TcpSocket sock: TcpSocket {}
    property bool connected: false
    property string host: (argv.length > 1) ? argv[1] : "127.0.0.1"
    property int port: (argv.length > 2) ? parseInt(argv[2]) : 0

    Component.onCompleted: {
        if (!port) {
            console.error("usage: qorejs examples/tui/remote-screen-client.qml <host> <port>")
            exit(1)
        }
        if (!term.isInteractive()) {
            console.error("not a tty — run this in a real terminal")
            exit(1)
        }

        // Keys
        term.input.connect(function (b) { sock.write(term.frame(0x01, b)) })
        // A new size of the window
        term.resized.connect(function (c, r) {
            sock.write(term.frame(0x02, JSON.stringify({ cols: c, rows: r })))
        })
        // What the Screen draws
        sock.readyRead.connect(function () { term.write(sock.readAll()) })

        // First the size and what the terminal can do.
        sock.connected.connect(function () {
            root.connected = true
            var hs = JSON.stringify({ cols: term.cols(), rows: term.rows(), tier: "truecolor" })
            sock.write(term.frame(0x03, hs))
        })
        // The other side is gone.
        sock.disconnected.connect(function () {
            term.stop()
            console.error("\ndisconnected — terminal restored")
            exit(0)
        })

        term.start()                              // grab the local terminal (raw + alt-screen)
        sock.connectToHost(host, port)
        connectWatchdog.start()
    }

    // Not to hang in raw mode.
    property Timer connectWatchdog: Timer {
        interval: 3000; repeat: false
        onTriggered: {
            if (!root.connected) {
                term.stop()
                console.error("could not connect to " + root.host + ":" + root.port)
                exit(1)
            }
        }
    }
}
