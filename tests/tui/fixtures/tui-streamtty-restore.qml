import QtQml
import Tui
import Qore.Network  // TcpSocket {} — host-portable network plugin

// A Screen with a mouse on the socket argv[0], which calls exit(0) (test-tui-streamtty-restore.sh). The
// terminal at the other end has to get back what it had. That is done on aboutToQuit, as nothing
// is destroyed when a process ends.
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
