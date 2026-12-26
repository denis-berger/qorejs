#!/usr/bin/env qorejs
// requires: httpserver
// Scripted WebSocket peer for test-serve-ws.sh — the ws twin of serve-client.js,
// a deterministic stand-in for the interactive `qorejs --remote-ui` so the
// default (ws) transport of `--serve` can be tested without a PTY. Connects,
// sends the §7.1 handshake as a BINARY message, waits for the served Screen's
// marker in the rendered ANSI, sends a framed 'q', and confirms the host tore
// the session down.
//
// Frames go out as binary because ws.send(<string>) sends a TEXT message —
// text is the control channel, not the tty stream. Building a Uint8Array is the
// byte-exact path (a JS string cannot carry arbitrary bytes to the wire here).
//
// argv[1] = port on 127.0.0.1. No async/await (V4, quirk #2).

var { WebSocket } = require('qore:httpserver');

var port = parseInt(argv[1], 10);
if (!port) { print("usage: serve-ws-client.js <port>"); exit(1); }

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
var recv = "";
var sentKey = false;
var finished = false;

// QOREJS_TEST_DELAY: the handshake of a client on a slow link, in ms.
ws.connected.connect(function () {
    setTimeout(function () {
        ws.send(frame(0x03, JSON.stringify({ cols: 80, rows: 24, tier: "truecolor" })));
    }, parseInt(Sys.getenv("QOREJS_TEST_DELAY") || "0", 10));
});

ws.binaryMessage.connect(function (buf) {
    var clean = String(buf).replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "");
    recv += clean;
    if (recv.indexOf("SERVE_MARK") >= 0 && !sentKey) {
        sentKey = true;
        print("CLIENT_SAW_MARK");
        ws.send(frame(0x01, "q"));   // framed KEYS -> served Screen -> done -> teardown
    }
});

ws.closed.connect(function () {
    if (finished || !sentKey) return;
    finished = true;
    print("CLIENT_OK");              // host tore the session down
    exit(0);
});

// Credential + TLS trust, when the case under test set them
// (test-remote-auth.sh / test-remote-tls.sh). A qorejs peer sends its token as a
// handshake header, never in the URL.
var opts = {};
var token = Sys.getenv("QOREJS_REMOTE_TOKEN");
if (token) opts.headers = { "Authorization": "Bearer " + token };
// A browser peer's `Origin`, faked so the allow-list policy is testable without
// a browser (QOREJS_ALLOW_ORIGIN cases in test-remote-auth.sh).
var origin = Sys.getenv("QOREJS_TEST_ORIGIN");
if (origin) {
    opts.headers = opts.headers || {};
    opts.headers["Origin"] = origin;
}
var insecure = Sys.getenv("QOREJS_TLS_INSECURE") === "1";
if (insecure) opts.insecure = true;
var ca = Sys.getenv("QOREJS_TLS_CA");
if (ca) opts.caFile = ca;

var scheme = (insecure || ca) ? "wss" : "ws";
ws.open(scheme + "://127.0.0.1:" + port + "/screen", opts);

setTimeout(function () { print("FAIL: client timed out"); exit(1); }, 4000);
