import QtQml
import Tui
import Qore.Network

// A Screen on a socket: 30x10 by the handshake, then 50x15 by a RESIZE frame (§7.1). Its own columns
// and rows are checked, as a Label would be a picture behind.

// qorejs control frame: [type:u8][len:u32 BE][payload] (header all <0x80). Defined
// as a Screen method — QML disallows a top-level function before the root object.

Screen {
    id: screen
    ttyDevice: sock
    property var conn: null   // the accepted connection (server side), for the resize write

    function frame(type, payload) {
        var n = payload.length
        return String.fromCharCode(type, (n >> 24) & 255, (n >> 16) & 255,
                                   (n >> 8) & 255, n & 255) + payload
    }

    Label { text: "resize test" }

    TcpSocket { id: sock }

    TcpServer {
        id: srv
        onNewConnection: {
            var acc = srv.nextPendingConnection()
            screen.conn = acc
            // Handshake at 30x10 (not the default 80x24) -> Screen becomes ready
            // and renders at the advertised size.
            acc.write(screen.frame(0x03, JSON.stringify({ cols: 30, rows: 10, tier: "16" })))
            resizer.start()   // after the handshake render settles, send the resize
        }
    }

    // Host-side verdict: the resize frame set the Screen's own size to 50x15.
    onColumnsChanged: {
        if (screen.columns === 50 && screen.rows === 15) {
            console.error("STREAMTTY_RESIZE_OK")
            exit(0)
        }
    }

    Timer {
        id: resizer; interval: 250; repeat: false
        onTriggered: {
            if (screen.conn)
                screen.conn.write(screen.frame(0x02, JSON.stringify({ cols: 50, rows: 15 })))
        }
    }

    Timer {                                   // watchdog
        interval: 3000; repeat: false; running: true
        onTriggered: { console.error("FAIL: resize round-trip timed out"); exit(1) }
    }

    Component.onCompleted: srv.listen("127.0.0.1", 0)
    Timer {
        interval: 50; repeat: false; running: true
        onTriggered: sock.connectToHost("127.0.0.1", srv.serverPort())
    }
}
