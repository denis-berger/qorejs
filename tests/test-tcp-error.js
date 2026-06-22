#!/usr/bin/env qorejs
// requires: network
var { QTcpSocket } = require('qore:network');
// Test QTcpSocket error path — connection refused fires errorOccurred with
// the correct error code.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var sock = new QTcpSocket();

sock.errorOccurred.connect(function () {
    assert(sock.error() === QTcpSocket.ConnectionRefusedError,
           "error code: expected ConnectionRefusedError (" +
           QTcpSocket.ConnectionRefusedError + "), got " + sock.error());
    assert(sock.state() === QTcpSocket.UnconnectedState,
           "state after error: got " + sock.state());
    console.log("OK: tcp_error");
    exit(0);
});

// Nothing should be listening on this port.
sock.connectToHost("127.0.0.1", 18740);

setTimeout(function () {
    console.error("FAIL: errorOccurred never fired");
    exit(1);
}, 5000);
