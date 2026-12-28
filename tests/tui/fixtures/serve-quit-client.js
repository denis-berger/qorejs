#!/usr/bin/env qorejs
// A client of `--serve` for test-serve-quit.sh: types `keys` (argv[2]) into the screen at
// 127.0.0.1:argv[1] once it is drawn, and prints ENDED when the server closes the connection.
// Without keys it stays until the screen shows one more, typed by itself, and prints ALIVE.
var { QTcpSocket } = require('qore:network');

var sock = new QTcpSocket(), keys = argv[2] || "", text = "", typed = false;

function frame(type, payload) {
    var n = payload.length;
    return String.fromCharCode(type, (n >> 24) & 255, (n >> 16) & 255, (n >> 8) & 255, n & 255) + payload;
}
sock.connected.connect(function () { sock.write(frame(0x03, JSON.stringify({ cols: 80, rows: 24, tier: "truecolor" }))); });
sock.disconnected.connect(function () { print("ENDED"); exit(0); });
sock.readyRead.connect(function () {
    text += sock.readAll().toString().replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "");
    if (!typed && text.indexOf("0 keys") >= 0) {
        typed = true;
        text = "";
        if (keys) return sock.write(frame(0x01, keys));
        print("DRAWN");
        setTimeout(function () { sock.write(frame(0x01, "a")); }, 1500);
    } else if (typed && !keys && text.indexOf("1") >= 0) {
        print("ALIVE");
        exit(0);
    }
});
sock.connectToHost("127.0.0.1", parseInt(argv[1], 10));
setTimeout(function () { print("FAIL: client timed out: " + text); exit(1); }, 6000);
