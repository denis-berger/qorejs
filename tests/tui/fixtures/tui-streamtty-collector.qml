import QtQml
import Qore.Network

// StreamTty exit-restore collector (§5.3 + §7.1) — the "client terminal" half of
// test-tui-streamtty-restore.sh. Listens on an ephemeral port, announces it on
// stderr (COLLECTOR_PORT=), then accumulates every byte the TUI host sends over
// the socket. On a new connection it sends a HANDSHAKE frame so the host Screen
// becomes ready, renders LIVE, and emits the alt-screen ENTER (?1049h). When the
// collector has seen the enter AND the full restore sequence (mouse disable +
// show cursor + leave alt-screen), it prints STREAMTTY_RESTORE_OK. A separate
// process from the host so the host's aboutToQuit -> StreamTty::stop() restore
// (loop unwinding) is observed here with a live event loop.

// qorejs control frame: [type:u8][len:u32 BE][payload] (header all <0x80).
// (Defined as a local function inside the handler below — QML disallows a
// top-level function before the root object.)

QtObject {
    id: root
    property string raw: ""

    property TcpServer srv: TcpServer {
        onNewConnection: {
            function frame(type, payload) {
                var n = payload.length
                return String.fromCharCode(type, (n >> 24) & 255, (n >> 16) & 255,
                                           (n >> 8) & 255, n & 255) + payload
            }
            var acc = srv.nextPendingConnection()
            acc.readyRead.connect(function() {
                root.raw += acc.readAll().toString()
                var r = root.raw
                // Enter (handshake) + the full restore sequence (§5.3). The enter
                // ?1049h is now sent at handshake (§7.1), and the restore's ?1049l
                // leaves the alt-screen on the host's normal exit.
                if (r.indexOf("\x1b[?1049h") >= 0 &&    // entered alt-screen (handshake)
                    r.indexOf("\x1b[?1006l") >= 0 &&    // mouse SGR disabled on exit
                    r.indexOf("\x1b[?1002l") >= 0 &&    // mouse button+drag disabled
                    r.indexOf("\x1b[?25h") >= 0 &&      // cursor shown
                    r.indexOf("\x1b[?1049l") >= 0) {    // left alt-screen
                    console.error("STREAMTTY_RESTORE_OK")
                    Qt.exit(0)
                }
            })
            // Handshake first so the host renders + enters the alt-screen.
            acc.write(frame(0x03, JSON.stringify({ cols: 80, rows: 24, tier: "16" })))
            // A dropped connection without the restore markers is a failure.
            acc.disconnected.connect(function() {
                if (root.raw.indexOf("\x1b[?1049l") < 0) {
                    console.error("FAIL: connection closed without restore sequence")
                    Qt.exit(1)
                }
            })
        }
    }

    property Timer watchdog: Timer {
        interval: 5000; repeat: false; running: true
        onTriggered: { console.error("FAIL: collector timed out"); Qt.exit(1) }
    }

    Component.onCompleted: {
        srv.listen("127.0.0.1", 0)
        console.error("COLLECTOR_PORT=" + srv.serverPort())   // shell driver parses this
    }
}
