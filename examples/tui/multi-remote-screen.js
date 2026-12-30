#!/usr/bin/env qorejs
// Many Tui Screens in one process, one for each TCP connection. Only the terminal of the process
// can have no more than one.
//
// Runs by itself: a few clients connect, look for the number of their session and type "q".

var { QTcpServer, QTcpSocket } = require('qore:network');

// [type:u8][len:u32 BE][payload], see remote-screen.js.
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

server.newConnection.connect(function () {
    while (server.hasPendingConnections()) {
        var sock = server.nextPendingConnection();
        var id = ++nextId;
        // Both have to be there before the Screen is complete.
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

// --- The clients: terminals elsewhere ---
function openClient(n) {
    var client = new QTcpSocket();
    var recv = "";
    client.readyRead.connect(function () {
        recv += client.readAll().toString();
        // There are escape codes inside of "Session #N".
        var visible = recv.replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "");
        if (/Session #\d/.test(visible) && !client.__answered) {
            client.__answered = true;
            var m = visible.match(/Session #(\d+)/);
            print("client " + n + " sees " + (m ? m[0] : "?") + " → sending 'q'");
            client.write(frame(0x01, "q"));
        }
    });
    // The size: with it the Screen is ready and draws.
    client.connected.connect(function () {
        client.write(frame(0x03, JSON.stringify({ cols: 80, rows: 24, tier: "truecolor" })));
    });
    client.connectToHost("127.0.0.1", port);
    return client;
}

var clients = [];
for (var i = 1; i <= CLIENTS; i++)
    clients.push(openClient(i));
