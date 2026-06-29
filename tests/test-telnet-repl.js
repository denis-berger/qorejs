#!/usr/bin/env qorejs
// requires: network
// Spawn examples/telnet-repl.js on a reserved port, connect a QTcpSocket client,
// and assert that evaluated JS echoes back over the socket: cross-line state
// persistence AND that synchronous console.log/print output is captured to the
// client (repl.evaluateLogged). Models test-examples.js (QProcess harness) +
// test-tcp-server.js (socket client).
var { QTcpServer, QTcpSocket } = require('qore:network');

var BIN    = __dirname + "/../build/qorejs";
var SCRIPT = __dirname + "/../examples/telnet-repl.js";

// Reserve an ephemeral port for the example to bind. This avoids depending on
// the server's stdout banner — JsProcess doesn't surface readyReadStandardOutput
// (inherited signal, quirk #20). Tiny close→rebind race on localhost, negligible
// for a test.
var reserve = new QTcpServer();
if (!reserve.listen("127.0.0.1", 0)) { console.error("FAIL: reserve listen"); exit(1); }
var port = reserve.serverPort();
reserve.close();

var proc = new QProcess();
var sock = new QTcpSocket();
var replies = "";
var done = false;
var attempts = 0;

function finish(ok, msg) {
    if (done) return;
    done = true;
    try { sock.disconnectFromHost(); } catch (e) {}
    proc.kill();
    if (!ok) { console.error("FAIL:", msg); exit(1); }
    console.log("TELNET_REPL_OK");
    exit(0);
}

sock.connected.connect(function () {
    // 5+5 → 10 ; var x = 40 (undefined → quiet) ; x + 2 → 42 (state persists) ;
    // console.log + print → captured to the socket (not server stdout).
    // Then TAB completion over the socket: inline-complete a class method, and
    // pull a signature inside a call (both resolve via the QFile global, so no
    // prior state is needed — the TAB handler runs before the line evals).
    sock.write("5+5\nvar x = 40\nx + 2\nconsole.log(\"LOGOK\")\nprint(\"PRINOK\")\n"
               + "QFile.clo\t\n"        // TAB → inline-complete to QFile.close
               + "QFile.open(\t");      // TAB inside a call → signature bool open(int)
});
sock.readyRead.connect(function () {
    replies += sock.readAll().toString();
    // All are unambiguous tokens absent from the banner/prompt text; the two
    // completion echoes prove complete()/signature() are wired over the socket.
    if (replies.indexOf("10") !== -1 && replies.indexOf("42") !== -1 &&
        replies.indexOf("LOGOK") !== -1 && replies.indexOf("PRINOK") !== -1 &&
        replies.indexOf("QFile.close") !== -1 && replies.indexOf("bool open(int)") !== -1)
        finish(true);
});
sock.errorOccurred.connect(function () {
    // ConnectionRefused (== 0) until the example finishes binding: retry a few
    // times, then give up. A post-connect error has a different code → fail.
    if (sock.error() === 0 && attempts < 25) {
        attempts++;
        setTimeout(function () { sock.connectToHost("127.0.0.1", port); }, 100);
        return;
    }
    finish(false, "socket error: " + sock.errorString());
});

proc.start(BIN, [SCRIPT, String(port)]);
setTimeout(function () { sock.connectToHost("127.0.0.1", port); }, 50);

setTimeout(function () {
    finish(false, "timeout (port=" + port + " replies=" + JSON.stringify(replies) + ")");
}, 6000);
