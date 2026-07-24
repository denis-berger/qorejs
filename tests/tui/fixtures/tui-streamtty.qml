import QtQml
import Tui
import Qore.Network  // TcpServer {} / TcpSocket {} — host-portable network plugin

// StreamTty loopback with the §7.1 handshake. A Screen backed by a TcpSocket
// (ttyDevice) renders to a loopback TcpServer; the server's accepted end is the
// "client" — it opens with a HANDSHAKE frame (cols/rows/tier) so the Screen's
// StreamTty becomes ready and renders, then reads the rendered ANSI and sends a
// framed KEYS 'q' back. Proves the ttyDevice swap + framed protocol + readiness
// gate end-to-end. Handshakes at exactly 80x24 on purpose — that is the
// short-circuit trap (setSize's same-value guard would swallow the sizeChanged
// emit and wedge the screen blank); the handshake path bypasses it.

// qorejs control frame: [type:u8][len:u32 BE][payload]. Header bytes are all
// <0x80 so a JS string -> QByteArray (UTF-8) reproduces them byte-for-byte.
// (Defined as a local function inside the handler below — QML disallows a
// top-level function before the root object.)

Screen {
    id: screen
    ttyDevice: sock
    property bool sentKey: false
    property string recvBuf: ""

    Label { id: lbl; text: "loading" }

    TcpSocket {
        id: sock
        onConnected: lbl.text = "REMOTE_OK"   // tree change -> scheduleRender (deferred until ready)
    }

    TcpServer {
        id: srv
        onNewConnection: {
            function frame(type, payload) {
                var n = payload.length
                return String.fromCharCode(type, (n >> 24) & 255, (n >> 16) & 255,
                                           (n >> 8) & 255, n & 255) + payload
            }
            var acc = srv.nextPendingConnection()
            acc.readyRead.connect(function() {
                var raw = acc.readAll()
                var clean = raw.toString().replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "")
                screen.recvBuf = screen.recvBuf + clean
                if (screen.recvBuf.indexOf("REMOTE_OK") >= 0 && !screen.sentKey) {
                    screen.sentKey = true
                    acc.write(frame(0x01, "q"))     // framed KEYS -> StreamTty -> KeyParser
                }
            })
            // Open with the handshake so the Screen's StreamTty becomes ready and
            // the deferred render fires (first frame on first sizeChanged).
            acc.write(frame(0x03, JSON.stringify({ cols: 80, rows: 24, tier: "truecolor" })))
        }
    }

    onKeyPressed: {
        if (text === "q") {                   // round-tripped input -> done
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
