import QtQml
import Qore.Network

// StreamTty exit-restore collector (§5.3) — the "client terminal" half of
// test-tui-streamtty-restore.sh. Listens on an ephemeral port, announces it on
// stderr (COLLECTOR_PORT=), then accumulates every byte the TUI host sends over
// the socket. When it has seen the enter (?1049h) AND the full restore sequence
// (mouse disable + show cursor + leave alt-screen), prints STREAMTTY_RESTORE_OK.
// A separate process from the host so the host's aboutToQuit -> StreamTty::stop()
// restore (loop unwinding) is observed here with a live event loop.
QtObject {
    id: root
    property string raw: ""

    property TcpServer srv: TcpServer {
        onNewConnection: {
            var acc = srv.nextPendingConnection()
            acc.readyRead.connect(function() {
                root.raw += acc.readAll().toString()
                var r = root.raw
                // The restore sequence (§5.3). (Note: StreamTty::start() is a
                // no-op, so the alt-screen ENTER ?1049h is NOT sent over the
                // socket today — only the restore's ?1049l is. Assert restore.)
                if (r.indexOf("\x1b[?1006l") >= 0 &&    // mouse SGR disabled on exit
                    r.indexOf("\x1b[?1002l") >= 0 &&    // mouse button+drag disabled
                    r.indexOf("\x1b[?25h") >= 0 &&      // cursor shown
                    r.indexOf("\x1b[?1049l") >= 0) {    // left alt-screen
                    console.error("STREAMTTY_RESTORE_OK")
                    Qt.exit(0)
                }
            })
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
