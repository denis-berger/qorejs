#!/usr/bin/env qorejs
// For test-rtt-lifetime.sh: an RTT channel, as `openocd rtt server start <port> <channel>`.
// Prints its port and runs until killed.
//
// A process of its own, since a QTcpServer that listens keeps its process alive, and whether the
// session does that is what the test asks.
var { QTcpServer } = require("qore:network");

var srv = new QTcpServer();
if (!srv.listen("127.0.0.1", 0)) {
    console.error("FAIL: fake rtt server could not listen");
    exit(1);
}

// Hold the accepted peer so the connection isn't reset.
var peers = [];
srv.newConnection.connect(function () { peers.push(srv.nextPendingConnection()); });

console.log(String(srv.serverPort()));
