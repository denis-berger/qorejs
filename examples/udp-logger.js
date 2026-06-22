#!/usr/bin/env qorejs
var { QUdpSocket } = require('qore:network');
// UDP log receiver — bind a port and print all incoming datagrams.
// Usage: qorejs examples/udp-logger.js [port]
// Send logs with: echo "hello" | nc -u 127.0.0.1 9000

var port = parseInt(argv[1]) || 9000;

var sock = new QUdpSocket();
if (!sock.bind(port)) {
    console.error("failed to bind UDP port", port, "—", sock.errorString());
    exit(1);
}
console.log("listening on UDP port", port, "(Ctrl-C to stop)");

sock.readyRead.connect(function () {
    while (sock.hasPendingDatagrams()) {
        var msg = sock.readDatagram().toString().replace(/\r?\n$/, "");
        console.log("[" + Qt.formatDateTime(new Date(), "hh:mm:ss") + "]", msg);
    }
});

onSignal("SIGTERM", function () {
    console.log("SIGTERM — shutting down");
    sock.close();
    exit(0);
});

onSignal("SIGINT", function () {
    console.log("SIGINT — shutting down");
    sock.close();
    exit(0);
});
