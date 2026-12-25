#!/usr/bin/env qorejs
// Serve MANY Tui Screens from one process — one per TCP connection. This is the
// use case the whole terminal abstraction exists for (plans/011-tui-terminal-
// abstraction.md §6): the old single `s_active` pointer forced one Screen per
// process; the registry lets N coexist on one event loop. Each incoming socket
// gets its own Screen wrapped around a StreamTty (a StreamTty owns no controlling
// terminal, so the one-per-process guard only ever fires for the local terminal).
//
// SELF-CONTAINED: after listening, it opens CLIENTS loopback clients that each
// connect, read their rendered frame (which carries a distinct session id proving
// the Screens are independent), and send 'q'. The host tears down each Screen as
// its client leaves and exits 0 once all are gone — so it runs unattended (and in
// the example suite). A real deployment drops the loopback half and accepts remote
// terminals.
//
// Note (V4, quirk #2): no async/await — plain callbacks.

var { QTcpServer, QTcpSocket } = require('qore:network');

// qorejs control frame: [type:u8][len:u32 BE][payload] (header all <0x80).
function frame(type, payload) {
    var n = payload.length;
    return String.fromCharCode(type, (n >> 24) & 255, (n >> 16) & 255,
                               (n >> 8) & 255, n & 255) + payload;
}

var CLIENTS = 3;

var server = new QTcpServer();
if (!server.listen("127.0.0.1", 0)) {
    print("listen failed:", server.errorString());
    exit(1);
}
var port = server.serverPort();
print("serving " + CLIENTS + " Tui Screens on 127.0.0.1:" + port);

var comp = Qt.createComponent("file://" + __dirname + "/multi-remote-screen.qml");
if (comp.status === 3 /* Error */) {
    print("multi-remote-screen.qml:", comp.errorString());
    exit(1);
}

var nextId = 0;      // session id handed to each new Screen
var liveScreens = 0; // Screens currently up
var closedCount = 0; // Screens torn down

var watchdog = setTimeout(function () {
    print("timed out — served " + closedCount + "/" + CLIENTS);
    exit(1);
}, 8000);

// Server side: each connection gets its own Screen over its own socket.
server.newConnection.connect(function () {
    while (server.hasPendingConnections()) {
        var sock = server.nextPendingConnection();
        var id = ++nextId;
        // ttyDevice + connId must be set before completion → pass to createObject.
        var screen = comp.createObject(null, { ttyDevice: sock, connId: id });
        if (!screen) {
            print("session #" + id + ": Screen creation failed (guard rejected?)");
            exit(1);
        }
        liveScreens++;
        print("session #" + id + " up (" + liveScreens + " live)");

        (function (scr, sid) {
            scr.done.connect(function () {
                scr.destroy();
                liveScreens--;
                closedCount++;
                print("session #" + sid + " gone (" + liveScreens + " live, "
                      + closedCount + "/" + CLIENTS + " served)");
                if (closedCount === CLIENTS) {
                    clearTimeout(watchdog);
                    print("all sessions served by one process — host resumes");
                    exit(0);
                }
            });
        })(screen, id);
    }
});

// --- Loopback clients: stand in for CLIENTS independent remote terminals ---
function openClient(n) {
    var client = new QTcpSocket();
    var recv = "";
    client.readyRead.connect(function () {
        recv += client.readAll().toString();
        // The banner is styled (markup → SGR runs), so "Session #N" is split by
        // escape codes in the RAW stream; search the STRIPPED visible text.
        var visible = recv.replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "");
        if (/Session #\d/.test(visible) && !client.__answered) {
            client.__answered = true;
            var m = visible.match(/Session #(\d+)/);
            print("client " + n + " sees " + (m ? m[0] : "?") + " → sending 'q'");
            client.write(frame(0x01, "q"));
        }
    });
    // §7.1: handshake so each Screen becomes ready and renders its session banner.
    client.connected.connect(function () {
        client.write(frame(0x03, JSON.stringify({ cols: 80, rows: 24, tier: "truecolor" })));
    });
    client.connectToHost("127.0.0.1", port);
    return client;
}

var clients = [];
for (var i = 1; i <= CLIENTS; i++)
    clients.push(openClient(i));
