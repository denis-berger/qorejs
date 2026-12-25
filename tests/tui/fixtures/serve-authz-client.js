#!/usr/bin/env qorejs
// requires: httpserver
// Raw ws peer for the screen-seam authz tests (plans/021-remote-authz.md §6).
// Speaks the seam by hand so the identity/control channel can be asserted
// without a PTY:
//
//   WELCOME <principal> <role>   — hello accepted, identity reached the host
//   ERROR <code> <msg>           — refused (bad token, hello-required, busy)
//   MARK <tag>                   — a rendered binary frame; <tag> is DOC_A /
//                                  DOC_B / AUTHZ_OK (which doc the host served)
//   LOG_FRAME <msg>              — a {t:"log"} record reached this peer
//   NO_LOG                       — the log wait elapsed with nothing
//
// argv[1] = port
// argv[2] = hello token; "_skip" sends a control frame BEFORE hello (probes the
//           hello-required gate); "_quiet" sends nothing and holds open (a
//           pending peer for the cap test).
// argv[3] = "log" ⇒ after welcome, subscribe to category "authzdev" and report
//           whether a record arrived (the log-grant test).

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
