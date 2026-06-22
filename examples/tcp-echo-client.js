#!/usr/bin/env qorejs
var { QTcpSocket } = require('qore:network');
// Connect to a TCP echo server, send a line, print the response.
// Usage: qorejs examples/tcp-echo-client.js [host] [port]

var host = argv[1] || "127.0.0.1";
var port = parseInt(argv[2]) || 7000;
var msg  = "hello from qorejs\n";

var sock = new QTcpSocket();

sock.connected.connect(function () {
    console.log("connected to", host + ":" + port);
    sock.write(msg);
});

sock.readyRead.connect(function () {
    console.log("echo:", sock.readAll().toString().trim());
    sock.disconnectFromHost();
});

sock.disconnected.connect(function () {
    console.log("disconnected");
    exit(0);
});

sock.errorOccurred.connect(function () {
    console.error("socket error:", sock.errorString());
    exit(1);
});

console.log("connecting to", host + ":" + port);
sock.connectToHost(host, port);

setTimeout(function () {
    console.error("timeout");
    exit(1);
}, 10000);
