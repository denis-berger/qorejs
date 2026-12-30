#!/usr/bin/env qorejs
// A client for test-serve-remote-ui.sh, on the port argv[1], as `qorejs --remote-ui` but without a
// terminal: handshake (§7.1), wait for the picture, send "q", and the host has to close.

var { QTcpSocket } = require('qore:network');

var port = parseInt(argv[1], 10);
if (!port) { print("usage: serve-client.js <port>"); exit(1); }

function frame(type, payload) {
    var n = payload.length;
    return String.fromCharCode(type, (n >> 24) & 255, (n >> 16) & 255,
                               (n >> 8) & 255, n & 255) + payload;
}

var sock = new QTcpSocket();
var recv = "";
var sentKey = false;
var finished = false;

sock.connected.connect(function () {
    // handshake: advertise a size + tier so the Screen becomes ready and renders
    sock.write(frame(0x03, JSON.stringify({ cols: 80, rows: 24, tier: "truecolor" })));
});

sock.readyRead.connect(function () {
    var clean = sock.readAll().toString().replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "");
    recv += clean;
    if (recv.indexOf("SERVE_MARK") >= 0 && !sentKey) {
        sentKey = true;
        print("CLIENT_SAW_MARK");
        sock.write(frame(0x01, "q"));   // framed KEYS -> served Screen -> done -> teardown
    }
});

sock.disconnected.connect(function () {
    // The host closes the socket once the served Screen emits `done` (our 'q').
    // exit() is deferred (quirk #7), so guard against a second delivery; an early
    // disconnect (before the round-trip) just lets the watchdog fail us.
    if (finished || !sentKey) return;
    finished = true;
    print("CLIENT_OK");                              // host tore the session down
    exit(0);
});

sock.connectToHost("127.0.0.1", port);

setTimeout(function () { print("FAIL: client timed out"); exit(1); }, 4000);
