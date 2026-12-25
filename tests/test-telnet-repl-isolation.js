#!/usr/bin/env qorejs
// requires: network
// Two simultaneous connections to examples/telnet-repl.js get INDEPENDENT state
// (plans/done/005-interactive-hosting.md, "Remainder 1"): a global set on connection A is
// invisible on B, and dropping A leaves B usable. This is the per-connection
// `Session` engine (plans/011-tui-terminal-abstraction.md §7.3) — before it, both
// connections shared the host engine and B would have seen A's variable.
var { QTcpServer, QTcpSocket } = require('qore:network');

var BIN    = __dirname + "/../build/qorejs";
var SCRIPT = __dirname + "/../examples/telnet-repl.js";

// Reserve an ephemeral port for the example to bind (same trick as
// test-telnet-repl.js: JsProcess doesn't surface the child's stdout).
var reserve = new QTcpServer();
if (!reserve.listen("127.0.0.1", 0)) { console.error("FAIL: reserve listen"); exit(1); }
var port = reserve.serverPort();
reserve.close();

var proc = new QProcess();
proc.start(BIN, [SCRIPT, String(port)]);

var done = false;
function finish(ok, msg) {
    if (done) return;
    done = true;
    proc.kill();
    // exit() is deferred (quirk #7) — execution continues, so return explicitly.
    if (!ok) { console.error("FAIL:", msg); exit(1); return; }
    console.log("TELNET_ISOLATION_OK");
    exit(0);
}

var a = new QTcpSocket(), b = new QTcpSocket();
var aBuf = "", bBuf = "";
var attempts = 0;

// A declares a global and reads it back.
a.connected.connect(function () { a.write("var MARKER = 7\nMARKER\n"); });
a.readyRead.connect(function () {
    aBuf += a.readAll().toString();
    if (aBuf.indexOf("7") >= 0 && b.state() === 0 /* UnconnectedState */)
        b.connectToHost("127.0.0.1", port);
});
a.errorOccurred.connect(function () {
    if (a.error() === 0 && attempts < 25) {       // ConnectionRefused: still binding
        attempts++;
        setTimeout(function () { a.connectToHost("127.0.0.1", port); }, 100);
    } else if (!done) {
        finish(false, "A: socket error " + a.error());
    }
});

// B must NOT see A's global; then A goes away and B must keep working.
b.connected.connect(function () { b.write("typeof MARKER\n"); });
b.readyRead.connect(function () {
    bBuf += b.readAll().toString();
    if (bBuf.indexOf("number") >= 0)
        return finish(false, "connection B saw A's global");
    if (bBuf.indexOf("undefined") >= 0 && bBuf.indexOf("42") < 0) {
        a.disconnectFromHost();                   // drop A mid-session
        setTimeout(function () { b.write("6*7\n"); }, 150);
    }
    if (bBuf.indexOf("42") >= 0)
        finish(true);
});

a.connectToHost("127.0.0.1", port);

setTimeout(function () { finish(false, "timeout"); }, 10000);
