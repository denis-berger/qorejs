#!/usr/bin/env qorejs
// requires: network
var { QUdpSocket } = require('qore:network');
// Test that QUdpSocket.close() releases the EventTracker so the process
// auto-quits without an explicit exit() call.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var recv = new QUdpSocket();
assert(recv.bind(18741), "bind");

var safetyTimer;

signalToPromise(recv, "readyRead").then(function () {
    var data = recv.readDatagram().toString();
    assert(data === "close-test", "data: got '" + data + "'");
    // Cancel the safety timer so it no longer holds the EventTracker.
    clearTimeout(safetyTimer);
    // close() releases the socket's tracker retain — process should auto-quit.
    recv.close();
    console.log("OK: udp_close");
    // No exit() — auto-quit must fire.
});

setTimeout(function () {
    var send = new QUdpSocket();
    send.writeDatagram("close-test", "127.0.0.1", 18741);
    send.close();
}, 50);

safetyTimer = setTimeout(function () {
    console.error("FAIL: process did not auto-quit after close()");
    exit(1);
}, 3000);
