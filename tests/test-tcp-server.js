#!/usr/bin/env qorejs
// requires: network
var { QTcpServer, QTcpSocket } = require('qore:network');
// QTcpServer echo round-trip: listen, accept, echo, verify reply.
var server = new QTcpServer();
var pass = 0;

server.newConnection.connect(function() {
    var client = server.nextPendingConnection();
    client.readyRead.connect(function() {
        client.write(client.readAll());
    });
    client.disconnected.connect(function() { client.close(); });
});

if (!server.listen("127.0.0.1", 0)) {
    console.log("FAIL: listen failed -", server.errorString());
    exit(1);
}
var port = server.serverPort();

var sock = new QTcpSocket();
sock.connected.connect(function() {
    sock.write("echo test\n");
});
sock.readyRead.connect(function() {
    var reply = sock.readAll().toString().trim();
    if (reply !== "echo test") {
        console.log("FAIL: expected 'echo test', got", JSON.stringify(reply));
        exit(1);
    }
    pass++;
    sock.disconnectFromHost();
});
sock.disconnected.connect(function() {
    server.close();
    if (pass === 1) {
        console.log("TCP_SERVER_OK");
        exit(0);
    } else {
        console.log("FAIL: unexpected pass count", pass);
        exit(1);
    }
});
sock.errorOccurred.connect(function() {
    console.log("FAIL: socket error -", sock.errorString());
    exit(1);
});

sock.connectToHost("127.0.0.1", port);

setTimeout(function() {
    console.log("FAIL: timeout");
    exit(1);
}, 5000);
