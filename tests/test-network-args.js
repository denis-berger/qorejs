#!/usr/bin/env qorejs
// requires: network httpserver
// Arguments the network bindings used to take without a word: a port that wraps
// (70000 listened on 4464), a request without a URL. And the sender of a datagram,
// which a script could not read. (plans/030-global-review.md, R3-18, R3-19, R3-22)
var N = require("qore:network"), H = require("qore:httpserver");
var T = require("../lib/test.js");

function refused(type, name, fn) {
    T.run(name, function () {
        var thrown = null;
        try { fn(); } catch (e) { thrown = e; }
        T.ok(thrown instanceof type, name + ": " + thrown);
    });
}
var tcp = new N.QTcpSocket(), tls = new N.QSslSocket(), udp = new N.QUdpSocket();
var web = new H.HttpServer(), srv = new N.QTcpServer(), nam = new N.QNetworkAccessManager();
refused(RangeError, "QTcpServer.listen",   function () { srv.listen("127.0.0.1", 70000) });
refused(RangeError, "QTcpSocket.connect",  function () { tcp.connectToHost("127.0.0.1", 65536) });
refused(RangeError, "QTcpSocket.connect with a mode", function () { tcp.connectToHost("127.0.0.1", -1, 3) });
refused(RangeError, "QSslSocket.connectEncrypted", function () { tls.connectToHostEncrypted("127.0.0.1", 70000) });
refused(RangeError, "QSslSocket.connect",  function () { tls.connectToHost("127.0.0.1", 70000) });
refused(RangeError, "QUdpSocket.bind",     function () { udp.bind(70000) });
refused(RangeError, "QUdpSocket.bindAddress", function () { udp.bindAddress("127.0.0.1", -5) });
refused(RangeError, "QUdpSocket.write",    function () { udp.writeDatagram("x", "127.0.0.1", 70000) });
refused(RangeError, "HttpServer.listen",   function () { web.listen("127.0.0.1", 70000) });
refused(RangeError, "HttpServer.listenTls", function () { web.listenTls("c", "k", "127.0.0.1", 70000) });
refused(TypeError,  "a request without a URL", function () { nam.get(new N.QNetworkRequest()) });
refused(TypeError,  "no request",          function () { nam.post({}, "x") });
T.run("nothing was started", function () {
    T.ok(!srv.isListening() && !web.isListening());
    T.equal(tcp.state(), N.QTcpSocket.UnconnectedState);
    T.equal(udp.receiveDatagram(), null);
});
T.run("the limits of a server", function () {
    T.deepEqual([web.maximumBodySize(), web.maxAllowedIncomingMessageSize(), web.maximumBacklog()],
                [32 << 20, 32 << 20, -1]);
    web.setMaximumBodySize(-1); web.setMaximumBacklog(1000);
    T.deepEqual([web.maximumBodySize(), web.maximumBacklog()], [-1, 1000]);
});
var failed = T.summary();

// Dual-stack on one side: its peer still has a plain IPv4 address, and can be
// answered at it.
var a = new N.QUdpSocket(), b = new N.QUdpSocket(), done = false;
a.bind(0); b.bindAddress("127.0.0.1", 0);
a.readyRead.connect(function () {
    var d = a.receiveDatagram();
    if (d.data.toString() !== "ping" || d.senderAddress !== "127.0.0.1" || d.senderPort !== b.localPort()
        || d.destinationPort !== a.localPort())
        failed = true;
    a.writeDatagram("pong", d.senderAddress, d.senderPort);
});
b.readyRead.connect(function () {
    done = b.receiveDatagram().data.toString() === "pong";
    a.close(); b.close();
    print(done ? "  ok: a datagram answered to its sender" : "FAIL: answer");
    exit(failed || !done ? 1 : 0);
});
b.writeDatagram("ping", "127.0.0.1", a.localPort());
setTimeout(function () { print("FAIL: no answer"); exit(1) }, 5000);
