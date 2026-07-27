#!/usr/bin/env qorejs
// Scripted peer for test-serve-multiclient.sh: connects to a --serve host,
// handshakes (§7.1), reports the SEQ=<n> the served document rendered, then
// holds the connection open for argv[2] ms so a SECOND client overlaps with it.
//
// argv[1] = port on 127.0.0.1, argv[2] = hold time in ms.

var { QTcpSocket } = require('qore:network');

var port = parseInt(argv[1], 10);
var hold = parseInt(argv[2], 10) || 500;
if (!port) { print("usage: serve-seq-client.js <port> <holdMs>"); exit(1); }

function frame(type, payload) {
    var n = payload.length;
    return String.fromCharCode(type, (n >> 24) & 255, (n >> 16) & 255,
                               (n >> 8) & 255, n & 255) + payload;
}

var sock = new QTcpSocket();
var recv = "";
var reported = false;

sock.connected.connect(function () {
    sock.write(frame(0x03, JSON.stringify({ cols: 80, rows: 24, tier: "truecolor" })));
});

sock.readyRead.connect(function () {
    recv += sock.readAll().toString().replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "");
    var m = /SEQ=(\d+)/.exec(recv);
    if (m && !reported) {
        reported = true;
        print("CLIENT_SEQ=" + m[1]);
        setTimeout(function () { sock.close(); exit(0); }, hold);
    }
});

sock.connectToHost("127.0.0.1", port);

setTimeout(function () { print("FAIL: client timed out"); exit(1); }, 6000);
