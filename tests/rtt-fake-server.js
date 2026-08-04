#!/usr/bin/env qorejs
// Helper for test-rtt-lifetime.sh — a standalone RTT channel pipe, standing in
// for `openocd rtt server start <port> <channel>`.
//
// It must run in its OWN process: a QTcpServer retains the EventTracker while
// listening (js-tcp-server.cpp:26-41), so a listener in the same process as the
// session under test would hold the event loop open by itself and the lifetime
// assertion would pass no matter what RttSession does.
//
// Prints the bound port on the first line, then serves until killed.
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
