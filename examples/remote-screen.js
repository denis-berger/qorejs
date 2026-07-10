#!/usr/bin/env qorejs
// Serve a Tui Screen over a TCP socket — the "remote UI" seam
// (plans/tui-terminal-abstraction.md Slice 2). A Screen normally renders to the
// local terminal (fd 0/1); here the host hands it a connected QTcpSocket via the
// `ttyDevice` property and the Screen wraps it in a StreamTty, so frames render
// out over the socket and keystrokes arrive back over it. The QML document
// (remote-screen.qml) is transport-agnostic — nothing in it mentions sockets.
//
// This example is SELF-CONTAINED: it also opens a loopback client that connects
// to its own server, reads the rendered frame, and sends 'q' — so it runs
// unattended (and in the example test suite) without an external terminal. A
// real deployment would instead accept a connection from a remote terminal
// client and skip the loopback half.
//
// Caveats (current Slice-2 limits):
//   * StreamTty renders at a fixed 80x24 — the client-size handshake (§7.1) is
//     not implemented yet, so a real remote terminal of another size is not yet
//     honored.
//   * StreamTty::start() does not switch the client into the alt-screen buffer
//     (no ?1049h out); only the on-exit restore flows. Fine for this demo.
//
// Note (V4, quirk #2): no async/await — plain callbacks.

var { QTcpServer, QTcpSocket } = require('qore:network');

var server = new QTcpServer();
if (!server.listen("127.0.0.1", 0)) {          // ephemeral loopback port
    print("listen failed:", server.errorString());
    exit(1);
}
var port = server.serverPort();
print("serving a Tui Screen on 127.0.0.1:" + port);

var screen = null;         // the live Screen (one per process)
var watchdog = setTimeout(function () {
    print("timed out waiting for the round-trip");
    exit(1);
}, 5000);

// Server side: a client connected — wrap its socket as the Screen's transport.
server.newConnection.connect(function () {
    var sock = server.nextPendingConnection();

    var comp = Qt.createComponent("file://" + __dirname + "/remote-screen.qml");
    if (comp.status === 3 /* Error */) {
        print("remote-screen.qml:", comp.errorString());
        exit(1);
    }
    // ttyDevice must be set before completion; pass it to createObject so the
    // Screen swaps its stand-in tty for a StreamTty over this socket.
    screen = comp.createObject(null, { ttyDevice: sock });

    // 'q' from the client → tear the Screen down (restores the client terminal
    // via the StreamTty restore seam) and finish. Never let the Screen call
    // Qt.quit — the host owns process lifetime.
    screen.done.connect(function () {
        screen.destroy();
        clearTimeout(watchdog);
        print("client disconnected — Screen torn down, host resumes");
        exit(0);
    });
});

// --- Loopback client: stands in for a remote terminal so the demo self-runs ---
var client = new QTcpSocket();
var frame = "";
client.readyRead.connect(function () {
    // The rendered ANSI arrives here. Strip CSI so we can show the visible text.
    var chunk = client.readAll().toString();
    frame += chunk;
    if (frame.indexOf("remote") >= 0 && !client.__answered) {
        client.__answered = true;
        var visible = frame.replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "").trim();
        print("--- client received frame ---");
        print(visible);
        print("--- sending 'q' ---");
        client.write("q");                     // a keystroke back over the socket
    }
});
client.connectToHost("127.0.0.1", port);
