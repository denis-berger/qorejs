#!/usr/bin/env qorejs
// requires: network
// Spawn the C++ embed example build/qore-console-server on a reserved port,
// connect a QTcpSocket client, and assert the same round-trip as the JS
// telnet-repl example — proving the C++ front-end is equivalent over the shared
// Repl core (cross-line state + console.log/print capture). Self-skips (exit 0)
// if the optional C++ binary wasn't built (Qt6::Network absent or examples off).
var { QTcpServer, QTcpSocket } = require('qore:network');

var BIN = __dirname + "/../build/qore-console-server";
var probe = new QFile(BIN);
if (!probe.open(QIODevice.ReadOnly)) {
    console.log("SKIP: qore-console-server not built");
    exit(0);
}
probe.close();

// Reserve an ephemeral port for the server (mirrors test-telnet-repl.js).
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
    console.log("CONSOLE_SERVER_OK");
    exit(0);
}

sock.connected.connect(function () {
    sock.write("5+5\nvar x = 40\nx + 2\nconsole.log(\"LOGOK\")\nprint(\"PRINOK\")\n");
});
sock.readyRead.connect(function () {
    replies += sock.readAll().toString();
    if (replies.indexOf("10") !== -1 && replies.indexOf("42") !== -1 &&
        replies.indexOf("LOGOK") !== -1 && replies.indexOf("PRINOK") !== -1)
        finish(true);
});
sock.errorOccurred.connect(function () {
    if (sock.error() === 0 && attempts < 25) {       // ConnectionRefused until bound
        attempts++;
        setTimeout(function () { sock.connectToHost("127.0.0.1", port); }, 100);
        return;
    }
    finish(false, "socket error: " + sock.errorString());
});

proc.start(BIN, [String(port)]);
setTimeout(function () { sock.connectToHost("127.0.0.1", port); }, 50);

setTimeout(function () {
    finish(false, "timeout (port=" + port + " replies=" + JSON.stringify(replies) + ")");
}, 6000);
