#!/usr/bin/env qorejs
// requires: network
var { QUdpSocket } = require('qore:network');
// Test QUdpSocket — bind, sendto, recvfrom on localhost.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var recv = new QUdpSocket();
var send = new QUdpSocket();

assert(recv.bind(18731), "recv bind");
assert(recv.localPort() === 18731, "recv port");

setTimeout(function () {
    send.writeDatagram("hello udp", "127.0.0.1", 18731);
}, 50);

signalToPromise(recv, "readyRead").then(function () {
    assert(recv.hasPendingDatagrams(), "has pending");
    var data = recv.readDatagram().toString();
    assert(data === "hello udp", "udp data: got '" + data + "'");
    exit(0);
});
