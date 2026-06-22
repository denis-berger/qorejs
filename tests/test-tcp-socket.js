#!/usr/bin/env qorejs
// requires: network
var { QTcpSocket } = require('qore:network');
// Test QTcpSocket — connect to a local echo server, send/receive, verify.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

// Start an echo server using socat.
var echo = new QProcess();
echo.start("/usr/bin/socat", ["-d", "-d", "TCP-LISTEN:18730,reuseaddr,fork", "ECHO"]);
var serverUp = echo.waitForStarted(3000);
assert(serverUp, "echo server started");

var sock = new QTcpSocket();
assert(sock !== null, "socket created");
assert(sock.state() === QTcpSocket.UnconnectedState, "initial state");

setTimeout(function () {
    sock.connectToHost("127.0.0.1", 18730);
}, 100);

sock.connected.connect(function () {
    assert(sock.state() === QTcpSocket.ConnectedState, "connected state");
    sock.write("hello tcp\n");
});

sock.readyRead.connect(function () {
    var data = sock.readAll().toString();
    assert(data === "hello tcp\n", "echo data: got '" + data + "'");
    sock.disconnectFromHost();
});

sock.disconnected.connect(function () {
    assert(sock.state() === QTcpSocket.UnconnectedState, "disconnected state");
    echo.terminate();
    echo.waitForFinished(2000);
    exit(0);
});

// Safety timeout.
setTimeout(function () {
    console.error("FAIL: test timed out");
    echo.terminate();
    exit(1);
}, 5000);
