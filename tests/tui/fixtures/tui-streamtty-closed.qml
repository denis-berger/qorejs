import QtQml
import Tui
import Qore.Network  // TcpServer {} / TcpSocket {} — host-portable network plugin

// StreamTty closed() relay: a Screen backed by a TcpSocket (ttyDevice). The
// loopback server accepts the connection then closes it — the host socket sees
// readChannelFinished, StreamTty emits closed(), and it relays
// tty → TuiTerminal → Screen.onClosed. Proves a dropped remote endpoint reaches
// the host so it can tear down / exit. One process: the receiver of closed() is
// the host, whose event loop is live.
Screen {
    id: screen
    ttyDevice: sock

    Label { text: "waiting for drop" }

    TcpSocket { id: sock }

    TcpServer {
        id: srv
        onNewConnection: {
            var acc = srv.nextPendingConnection()
            acc.close()                       // drop it → host sees readChannelFinished
        }
    }

    onClosed: {                               // the relay under test
        console.error("STREAMTTY_CLOSED_OK")
        exit(0)
    }

    Timer {                                   // watchdog
        interval: 3000; repeat: false; running: true
        onTriggered: { console.error("FAIL: closed() never fired"); exit(1) }
    }

    Component.onCompleted: srv.listen("127.0.0.1", 0)
    Timer {
        interval: 50; repeat: false; running: true
        onTriggered: sock.connectToHost("127.0.0.1", srv.serverPort())
    }
}
