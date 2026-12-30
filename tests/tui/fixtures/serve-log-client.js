#!/usr/bin/env qorejs
// requires: httpserver
// A client by hand for test-serve-log.sh, which asks for the log and prints:
//
//   LOG_FRAME <msg>     a record
//   NARRATION <msg>     one of the host itself, which must not come (§6.4)
//   NO_LOG              none came
//
// argv[1] = port, argv[2] = "expect-log" | "expect-none".

var { WebSocket } = require('qore:httpserver');

var port = parseInt(argv[1], 10);
var mode = argv[2] || "expect-log";
if (!port) { print("usage: serve-log-client.js <port> [expect-log|expect-none]"); exit(1); }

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
var gotLog = false;

ws.connected.connect(function () {
    ws.send(frame(0x03, JSON.stringify({ cols: 80, rows: 24, tier: "truecolor" })));
    // Ask for everything the host is willing to give — the point of the test is
    // that "everything" still excludes the host's own narration.
    ws.send(JSON.stringify({ t: "logfilter", "default": "dbg",
                             filters: { "serve-host": "dbg", "default": "dbg" } }));
});

ws.message.connect(function (text) {
    var f;
    try { f = JSON.parse(text); } catch (e) { return; }
    if (!f || f.t !== "log" || !f.rec) return;
    var msg = String(f.rec.msg);
    if (msg.indexOf("DEVICE_SAYS_HELLO") >= 0) {
        if (!gotLog) { gotLog = true; print("LOG_FRAME " + msg); }
    } else {
        // Anything else on this channel came from the host process itself.
        print("NARRATION " + f.rec.category + ": " + msg);
    }
});

ws.open("ws://127.0.0.1:" + port + "/screen");

setTimeout(function () {
    if (!gotLog) print("NO_LOG");
    print(mode === "expect-log" ? "CLIENT_DONE" : "CLIENT_DONE");
    exit(0);
}, 1500);
