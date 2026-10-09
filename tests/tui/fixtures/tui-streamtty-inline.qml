import QtQml
import Tui
import Qore.Network

// InlineRegion over a StreamTty (terminal-abstraction §7.5) + the connect-time
// size race (§7.6). An InlineRegion backed by a TcpSocket (ttyDevice); the
// loopback peer plays the remote terminal: it records every byte the region
// sends and writes the handshake AND a resize frame back-to-back in ONE write,
// so the resize lands before the handshake's first frame has rendered.
//
// Asserted on the peer's received stream:
//  - inline placement: no alt-screen enter (ESC[?1049h) ever reaches the peer;
//  - the region allocation (regionHeight newlines) reaches the peer before the
//    first frame — it is written at componentComplete, while the socket is
//    still unconnected, so it must not be lost;
//  - the region's content renders; a log() line scrolls into the peer's
//    scrollback (plain text above the region);
//  - the region's own size settles on the RESIZE frame (50 cols), not the
//    handshake's (30), and its content re-renders after it.

InlineRegion {
    id: region
    ttyDevice: sock
    regionHeight: 3
    property var conn: null
    property string got: ""        // every byte the peer received, as text
    property bool logged: false

    function frame(type, payload) {
        var n = payload.length
        return String.fromCharCode(type, (n >> 24) & 255, (n >> 16) & 255,
                                   (n >> 8) & 255, n & 255) + payload
    }
    function fail(msg) {
        console.error("FAIL: " + msg)
        console.error("--- peer stream ---\n" + JSON.stringify(got))
        Qt.exit(1)
    }

    Label { text: "inline-over-socket" }

    TcpSocket { id: sock }

    TcpServer {
        id: srv
        onNewConnection: {
            var acc = srv.nextPendingConnection()
            region.conn = acc
            acc.readyRead.connect(function() { region.got += acc.readAll().toString() })
            // Handshake + resize in ONE write: the resize races the first frame.
            acc.write(region.frame(0x03, JSON.stringify({ cols: 30, rows: 10, tier: "16" }))
                      + region.frame(0x02, JSON.stringify({ cols: 50, rows: 15 })))
            checker.start()
        }
    }

    Timer {
        id: checker; interval: 200; repeat: false
        onTriggered: {
            if (!region.logged) {
                region.logged = true
                region.log("LOGLINE-ABOVE")
                checker.start()            // let the log + re-render arrive
                return
            }
            var s = region.got
            if (s.indexOf("\x1b[?1049h") >= 0)
                return region.fail("inline region entered the alt screen")
            var first = s.indexOf("inline-over-socket")
            if (first < 0)
                return region.fail("region content never reached the peer")
            if (s.substring(0, first).indexOf("\n\n\n") < 0)
                return region.fail("region allocation (3 newlines) missing before the first frame")
            if (s.indexOf("LOGLINE-ABOVE") < 0)
                return region.fail("log() line never reached the peer")
            if (region.columns !== 50 || region.rows !== 15)
                return region.fail("size settled at " + region.columns + "x" + region.rows
                                   + ", want 50x15")
            console.error("STREAMTTY_INLINE_OK")
            Qt.exit(0)
        }
    }

    Timer {                                   // watchdog
        interval: 3000; repeat: false; running: true
        onTriggered: region.fail("timed out")
    }

    Component.onCompleted: srv.listen("127.0.0.1", 0)
    Timer {
        interval: 50; repeat: false; running: true
        onTriggered: sock.connectToHost("127.0.0.1", srv.serverPort())
    }
}
