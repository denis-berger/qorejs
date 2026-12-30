#!/usr/bin/env qorejs
// For test-serve-drop.sh, on the port argv[1]: waits for the picture and is gone without a word.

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
