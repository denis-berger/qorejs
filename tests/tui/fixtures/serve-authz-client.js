#!/usr/bin/env qorejs
// requires: httpserver
// A client by hand for the logins of `--serve` (plans/021-remote-authz.md §6). It prints:
//
//   WELCOME <principal> <role>   let in
//   ERROR <code> <msg>           refused
//   MARK <tag>                   which document it was given: DOC_A, DOC_B, AUTHZ_OK
//   LOG_FRAME <msg>              a log record
//   NO_LOG                       none came
//
// argv[1] = port
// argv[2] = token; "_skip" sends something before the hello, "_quiet" nothing at all
// argv[3] = "log" to ask for the log of "authzdev"

var { WebSocket } = require('qore:httpserver');

var port = parseInt(argv[1], 10);
var token = (argv.length > 2) ? argv[2] : "";
var logMode = (argv[3] === "log");
if (!port) { print("usage: serve-authz-client.js <port> [token] [log]"); exit(1); }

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
var welcomed = false;
var gotLog = false;
var markers = ["DOC_A", "DOC_B", "AUTHZ_OK"];

ws.connected.connect(function () {
    if (token === "_quiet") {
        return;                       // stay pending: send nothing
    }
    if (token === "_skip") {
        // A control frame before identity — the host must answer hello-required.
        ws.send(JSON.stringify({ t: "logfilter", "default": "dbg" }));
        return;
    }
    ws.send(JSON.stringify({ t: "hello", token: token, proto: 1 }));
    ws.send(frame(0x03, JSON.stringify({ cols: 80, rows: 24, tier: "truecolor" })));
});

ws.message.connect(function (text) {
    var f;
    try { f = JSON.parse(text); } catch (e) { return; }
    if (!f) return;
    if (f.t === "welcome") {
        welcomed = true;
        print("WELCOME " + f.principal + " " + f.role);
        if (logMode)
            ws.send(JSON.stringify({ t: "logfilter", "default": "off",
                                     filters: { "authzdev": "dbg" } }));
    } else if (f.t === "error") {
        print("ERROR " + (f.code || "") + " " + (f.msg || ""));
    } else if (f.t === "log" && f.rec) {
        if (!gotLog) { gotLog = true; print("LOG_FRAME " + f.rec.msg); }
    }
});

ws.binaryMessage.connect(function (buf) {
    var s = String(buf);
    for (var i = 0; i < markers.length; i++)
        if (s.indexOf(markers[i]) >= 0) { print("MARK " + markers[i]); return; }
});

ws.open("ws://127.0.0.1:" + port + "/screen");

setTimeout(function () {
    if (logMode && !gotLog) print("NO_LOG");
    print("CLIENT_DONE");
    exit(0);
}, logMode ? 2000 : 1500);
