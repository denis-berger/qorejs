#!/usr/bin/env qorejs
// log-net-collector.js — a dev-box log COLLECTOR for the Qore.LogNet network
// sink. It is a plain qore:network TCP server that prints every JSONL record
// devices push to it. Pair it with `log-net-forward.js` (connect-mode devices
// dial IN here) to see the "many headless targets -> one collector" workflow.
//
//   Terminal 1:  qorejs examples/log-net-collector.js 9099
//   Terminal 2:  qorejs examples/log-net-forward.js 127.0.0.1 9099
//
// The collector is NOT part of Qore.LogNet — the sink only SENDS; a collector is
// whatever receives (this, `nc -l -k 9099`, rsyslog, an aggregator). Stop with
// Ctrl-C, or pass `--once` to exit after the first client disconnects (used by
// the driver test).
var { QTcpServer } = require('qore:network');

var port = parseInt(argv[1]) || 9099;
var once = argv[2] === "--once";

var server = new QTcpServer();
if (!server.listen("0.0.0.0", port)) {
    console.error("collector: listen on port", port, "failed —", server.errorString());
    exit(1);
}
console.log("collector: listening on tcp/" + port + " (Ctrl-C to stop)");

server.newConnection.connect(function () {
    var conn = server.nextPendingConnection();
    var peer = conn.peerAddress() + ":" + conn.peerPort();
    console.log("collector: + " + peer + " connected");

    var buf = "";
    conn.readyRead.connect(function () {
        buf += String(conn.readAll());        // QByteArray -> ArrayBuffer -> UTF-8
        var nl;
        while ((nl = buf.indexOf("\n")) >= 0) {
            var line = buf.slice(0, nl);
            buf = buf.slice(nl + 1);
            if (!line.length) continue;
            // Pretty-print JSONL records; fall back to raw for the `line` format.
            try {
                var r = JSON.parse(line);
                console.log("[" + peer + "] " + r.level + " " + r.cat + ": " + r.msg
                            + (r.loc ? "  @ " + r.loc : ""));
            } catch (e) {
                console.log("[" + peer + "] " + line);
            }
        }
    });
    conn.disconnected.connect(function () {
        console.log("collector: - " + peer + " disconnected");
        if (once) { server.close(); exit(0); }
    });
});

onSignal("SIGINT",  function () { server.close(); exit(0); });
onSignal("SIGTERM", function () { server.close(); exit(0); });
