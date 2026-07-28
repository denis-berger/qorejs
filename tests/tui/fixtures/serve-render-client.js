#!/usr/bin/env qorejs
// requires: httpserver
// Raw screen-seam peer that reports what it was DRAWN, not what it was told:
// handshake, send one keystroke, and print the received ANSI with escape
// sequences stripped, so a test can grep the rendered cells. This is how the
// on-screen LogView pane is asserted without a pty.
//
// argv[1] = port, argv[2] = keystroke, argv[3] = ms to stay connected (default 2000).

var { WebSocket } = require('qore:httpserver');

var port = parseInt(argv[1], 10);
var key = argv[2] || "";
var waitMs = parseInt(argv[3] || "2000", 10);
if (!port) { print("usage: serve-render-client.js <port> <key> [waitMs]"); exit(1); }

function frame(type, payload) {
    var n = payload.length;
    var out = new Uint8Array(5 + n);
    out[0] = type;
    out[1] = (n >> 24) & 255; out[2] = (n >> 16) & 255;
    out[3] = (n >> 8) & 255;  out[4] = n & 255;
    for (var i = 0; i < n; i++) out[5 + i] = payload.charCodeAt(i) & 255;
    return out.buffer;
}

var ws = new WebSocket();

ws.connected.connect(function () {
    ws.send(frame(0x03, JSON.stringify({ cols: 100, rows: 24, tier: "truecolor" })));
    if (key)
        setTimeout(function () { ws.send(frame(0x01, key)); }, 400);
});

ws.binaryMessage.connect(function (buf) {
    // Diff frames interleave cursor moves with the cells; dropping the escapes
    // (and collapsing newlines) leaves the glyphs on one greppable line.
    var s = String(buf).replace(/\x1b\[[0-9;?]*[A-Za-z]/g, "")
                       .replace(/\x1b[()][A-Z0-9]/g, "");
    print("OUT " + s.replace(/[\r\n]+/g, " "));
});

ws.open("ws://127.0.0.1:" + port + "/screen");
setTimeout(function () { exit(0); }, waitMs);
