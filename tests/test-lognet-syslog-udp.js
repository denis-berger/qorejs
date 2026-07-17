#!/usr/bin/env qorejs
// requires: network lognet
// Qore.LogNet NetworkBackend syslog format over UDP (RFC 5424, RFC 5426
// transport): one datagram per record. In-process loopback — a QUdpSocket
// (qore:network) bound as the receiver gets what the connect-mode UDP backend
// sends. Asserts datagram count (one per record, no coalescing/splitting) and
// the PRI of each frame. TCP framing is covered by test-lognet-syslog.js.
var { QUdpSocket } = require('qore:network');
var { NetworkBackend } = require('qore:lognet');

function fail(msg) { console.error("FAIL:", msg); exit(1); }

var recv = new QUdpSocket();
if (!recv.bindAddress("127.0.0.1", 0)) fail("udp bind");
var port = recv.localPort();

var datagrams = [];
recv.readyRead.connect(function () {
    while (recv.hasPendingDatagrams())
        datagrams.push(String(recv.readDatagram()));   // QByteArray -> UTF-8
});

// Connect-mode UDP: connectToHost + write sends one datagram per write.
var nb = new NetworkBackend();
nb.host = "127.0.0.1"; nb.port = port; nb.transport = "udp"; nb.format = "syslog";
nb.setFilter("net", "wrn");
Log.addBackend(nb);

var net = Log.get("net");
net.inf("DROP_ME_below_filter");   // suppressed by the per-backend filter
net.wrn("KEEP_WARN");              // one datagram, PRI 132
net.err("KEEP_ERR");               // one datagram, PRI 131

var re = /^<(\d+)>1 \S+ \S+ \S+ \S+ - (\[(?:\\.|[^\]])*\]|-) (.*)\n$/;

setTimeout(function () {
    if (datagrams.length !== 2)
        fail("expected 2 datagrams, got " + datagrams.length + ": " + JSON.stringify(datagrams));

    var warn = datagrams.filter(function (d) { return d.indexOf("KEEP_WARN") !== -1; })[0];
    var err = datagrams.filter(function (d) { return d.indexOf("KEEP_ERR") !== -1; })[0];
    if (!warn) fail("KEEP_WARN datagram missing: " + JSON.stringify(datagrams));
    if (!err) fail("KEEP_ERR datagram missing: " + JSON.stringify(datagrams));

    var wm = re.exec(warn), em = re.exec(err);
    if (!wm) fail("warn not RFC 5424: " + JSON.stringify(warn));
    if (!em) fail("err not RFC 5424: " + JSON.stringify(err));
    if (wm[1] !== "132") fail("warn PRI " + wm[1] + " != 132 (local0·8+4): " + JSON.stringify(warn));
    if (em[1] !== "131") fail("err PRI " + em[1] + " != 131 (local0·8+3): " + JSON.stringify(err));

    // The trailing LF rides inside the datagram; it must not have created a
    // second "record" a receiver would parse (each datagram is exactly one frame).
    if (warn.split("\n").length !== 2 || err.split("\n").length !== 2)
        fail("datagram not exactly one frame + trailing LF");

    console.log("LOGNET_SYSLOG_UDP_OK");
    exit(0);
}, 900);

setTimeout(function () { fail("timeout — no datagrams received"); }, 4000);
