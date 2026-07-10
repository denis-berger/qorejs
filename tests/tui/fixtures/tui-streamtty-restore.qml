import QtQml
import Tui
import Qore.Network  // TcpSocket {} — host-portable network plugin

// StreamTty exit-restore host (§5.3) — the TUI half of
// test-tui-streamtty-restore.sh. Connects a TcpSocket to the collector (port in
// argv[0]), drives a fullscreen Screen over it with mouse tracking ON, forces a
// render, then exit(0). exit() posts quit → aboutToQuit → TuiScreenBase drove
// TuiTerminal::stop() (the tty is a non-self-restoring StreamTty), which writes
// the restore sequence and flushes it (waitForBytesWritten) to the collector.
//
// Proves the restore reaches the client on the NORMAL exit path — the owning
// objects leak at process exit, so ~TuiTerminal never runs; without the
// aboutToQuit hook the client would be stranded in alt-screen + hidden cursor.
Screen {
    id: screen
    ttyDevice: sock
    mouseMode: Screen.Explicit           // restore must disable mouse tracking
    property bool exiting: false

    Label { id: lbl; text: "loading" }

    TcpSocket {
        id: sock
        onConnected: {                    // socket live → render, then exit
            lbl.text = "LIVE"             // tree change → render → ANSI flows to collector
            if (!exiting) { exiting = true; tick.start() }
        }
    }

    // Give the LIVE render a tick to reach the wire, then exit → aboutToQuit →
    // TuiTerminal::stop() → StreamTty restore sequence flushed to the collector.
    Timer { id: tick; interval: 40; repeat: false; onTriggered: exit(0) }

    Timer {                               // watchdog
        interval: 4000; repeat: false; running: true
        onTriggered: { console.error("FAIL: host round-trip timed out"); exit(1) }
    }

    Timer {                               // connect once the socket is ready
        interval: 20; repeat: false; running: true
        onTriggered: sock.connectToHost("127.0.0.1", parseInt(argv[argv.length - 1]))
    }
}
