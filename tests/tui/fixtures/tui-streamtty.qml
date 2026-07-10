import QtQml
import Tui
import Qore.Network  // TcpServer {} / TcpSocket {} — host-portable network plugin

// StreamTty loopback: a Screen backed by a TcpSocket (ttyDevice), rendering to a
// loopback TcpServer that reads the ANSI and sends a keystroke back. Proves
// plans/tui-terminal-abstraction.md Slice 2 end-to-end — the Screen swaps its
// stand-in tty for a StreamTty over the socket (Decision §7.4 / §7.3), ANSI rung-1
// flows out, keystrokes flow back.
//
// Flow: Screen.ttyDevice = sock (set before completion → swap in initTerminal).
// Timer connects sock to a loopback server. On connect, flip the Label text → a
// diff render whose bytes now land on the connected socket → the server's
// accepted end reads "REMOTE_OK" (ANSI-stripped) and writes 'q' back. The Screen
// dispatches the key and prints STREAMTTY_OK + exits.
Screen {
    id: screen
    ttyDevice: sock
    property bool sentKey: false
    property string recvBuf: ""

    Label { id: lbl; text: "loading" }

    TcpSocket {
        id: sock
        onConnected: lbl.text = "REMOTE_OK"   // tree change → diff render → ANSI → accepted
    }

    TcpServer {
        id: srv
        onNewConnection: {
            var acc = srv.nextPendingConnection()
            acc.readyRead.connect(function() {
                var raw = acc.readAll()
                // Strip ANSI (CSI) so we can grep the visible text.
                var clean = raw.toString().replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "")
                screen.recvBuf = screen.recvBuf + clean
                if (screen.recvBuf.indexOf("REMOTE_OK") >= 0 && !screen.sentKey) {
                    screen.sentKey = true
                    acc.write("q")            // send a keystroke back over the socket
                }
            })
        }
    }

    onKeyPressed: {
        if (text === "q") {                   // round-tripped input → done
            console.error("STREAMTTY_OK")
            exit(0)
        }
    }

    Timer {                                   // watchdog: fail if no round-trip
        interval: 3000; repeat: false; running: true
        onTriggered: { console.error("FAIL: STREAMTTY round-trip timed out"); exit(1) }
    }

    Component.onCompleted: {
        srv.listen("127.0.0.1", 0)            // ephemeral port
        // Defer connect one tick so the server is listening.
    }
    Timer {
        interval: 50; repeat: false; running: true
        onTriggered: sock.connectToHost("127.0.0.1", srv.serverPort())
    }
}
