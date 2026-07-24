#!/usr/bin/env qorejs
// Scripted peer for test-serve-drop.sh — connects to a --serve host, handshakes,
// waits for the served Screen's marker, then HARD-DROPS the socket without
// sending a quit key. Exercises the server's disconnect teardown path
// (Screen.closed -> "session ended (client gone)"), the dual of the 'q'/done path.
//
// argv[1] = port on 127.0.0.1.

var { QTcpSocket } = require('qore:network');

var port = parseInt(argv[1], 10);
if (!port) { print("usage: serve-client-drop.js <port>"); exit(1); }

function frame(type, payload) {
    var n = payload.length;
    return String.fromCharCode(type, (n >> 24) & 255, (n >> 16) & 255,
                               (n >> 8) & 255, n & 255) + payload;
}

var sock = new QTcpSocket();
var recv = "";
var dropped = false;

sock.connected.connect(function () {
    sock.write(frame(0x03, JSON.stringify({ cols: 80, rows: 24, tier: "truecolor" })));
});

sock.readyRead.connect(function () {
    recv += sock.readAll().toString().replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "");
    if (recv.indexOf("SERVE_MARK") >= 0 && !dropped) {
        dropped = true;
        print("CLIENT_DROPPING");
        sock.abort();                       // hard close — no 'q', no clean shutdown
        setTimeout(function () { exit(0); }, 300);
    }
});

sock.connectToHost("127.0.0.1", port);
setTimeout(function () { print("FAIL: client timed out"); exit(1); }, 4000);
