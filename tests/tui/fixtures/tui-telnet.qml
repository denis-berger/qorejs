import QtQml
import Tui
import Qore.Network  // TcpServer {} / TcpSocket {} — host-portable network plugin

// TelnetTty loopback: the telnet twin of tui-streamtty.qml. A Screen backed by
// a TcpSocket with ttyProtocol "telnet" renders to a loopback TcpServer; the
// accepted end plays a STOCK telnet client — TTYPE (TERM) + NAWS so the tty
// becomes ready and the first frame renders at that size, then a second NAWS
// resizes the live screen, then a plain 'q' ends it. The server side of the
// negotiation (IAC WILL ECHO) is checked on the wire; the sizes are asserted
// QML-side (a diff render's bytes jump the cursor, so wire text is not a
// reliable assertion once the screen is live).
//
// IAC is 0xFF, so telnet byte frames are written as ArrayBuffer (Uint8Array) —
// a JS string would UTF-8-encode it into two bytes.

Screen {
    id: screen
    ttyDevice: sock
    ttyProtocol: "telnet"
    property bool sawNegotiation: false
    property bool sentResize: false
    property var acc: null
    property string recvBuf: ""

    Label { text: screen.columns + "x" + screen.rows }

    TcpSocket {
        id: sock
    }

    TcpServer {
        id: srv
        onNewConnection: {
            function B(arr) { return new Uint8Array(arr).buffer }
            function ttype(name) {
                var a = [255, 250, 24, 0, 73, 83]        // IAC SB TTYPE IS ...
                for (var i = 0; i < name.length; i++) a.push(name.charCodeAt(i))
                a.push(255); a.push(240)                 // IAC SE
                return B(a)
            }
            function naws(cols, rows) {
                return B([255, 250, 31, 0, (cols >> 8) & 255, cols & 255,
                          (rows >> 8) & 255, rows & 255, 255, 240])
            }
            function textOf(bytes) {                     // bytes -> latin-1 text
                var s = ""
                for (var i = 0; i < bytes.length; i++) s += String.fromCharCode(bytes[i])
                return s
            }
            var acc = srv.nextPendingConnection()
            screen.acc = acc
            acc.readyRead.connect(function() {
                var raw = new Uint8Array(acc.readAll())
                if (!screen.sawNegotiation)
                    for (var i = 0; i + 2 < raw.length; i++)
                        if (raw[i] === 255 && raw[i + 1] === 251 && raw[i + 2] === 1) {
                            screen.sawNegotiation = true; break   // IAC WILL ECHO
                        }
                screen.recvBuf += textOf(raw).replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "")
                if (screen.recvBuf.length > 0 && !screen.sentResize) {
                    screen.sentResize = true
                    acc.write(naws(120, 50))              // resize the LIVE screen
                }
            })
            // Open the way a telnet client does: answer our DO TTYPE, then NAWS
            // (ready -> first frame at 100x40).
            acc.write(ttype("xterm-256color"))
            acc.write(naws(100, 40))
        }
    }

    property bool sentKey: false

    onResized: {
        // The live screen followed the second NAWS. The QML truth, not the wire
        // bytes (see the header comment). The resize ack is a plain 'q' back —
        // keyPressed closes the loop.
        if (columns === 120 && rows === 50 && !sawNegotiation) {
            console.error("FAIL: no IAC WILL ECHO from the server")
            exit(1)
        }
        if (columns === 120 && rows === 50 && acc && !sentKey) {
            sentKey = true
            acc.write(new Uint8Array([113]).buffer)       // plain 'q'
        }
    }

    onKeyPressed: {
        if (text === "q") {                   // round-tripped input -> done
            console.error("TELNET_OK")
            exit(0)
        }
    }

    Timer {                                   // watchdog: fail if no round-trip
        interval: 4000; repeat: false; running: true
        onTriggered: { console.error("FAIL: TELNET round-trip timed out (buf=" + screen.recvBuf.slice(0, 100) + " size=" + columns + "x" + rows + ")"); exit(1) }
    }

    Component.onCompleted: srv.listen("127.0.0.1", 0)    // ephemeral port
    Timer {
        interval: 50; repeat: false; running: true
        onTriggered: sock.connectToHost("127.0.0.1", srv.serverPort())
    }
}
