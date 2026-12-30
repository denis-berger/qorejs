#!/usr/bin/env qorejs
// Prints the log of every device that connects, one line of JSON for each record:
//
//   qorejs examples/log-net-collector.js 9099 [--once]      # --once: until the first one is gone
//   qorejs examples/log-net-forward.js 127.0.0.1 9099
//
// `nc -l -k 9099` or rsyslog would do as well.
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
            // Not JSON with format "line".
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
