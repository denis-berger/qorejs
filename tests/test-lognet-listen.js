#!/usr/bin/env qorejs
// requires: network lognet
// Log.Net NetworkBackend listen-role (plan §7, step 3): mode="listen" binds
// a port and BROADCASTS each record to connected clients (a dev laptop `nc
// device port` tails). In-process: the backend listens, a QTcpSocket client
// (qore:network) connects, and we assert the client receives records logged
// AFTER it connected. Records emitted before a client connects go nowhere — not
// asserted here beyond "the client only sees post-connect records".
var { QTcpServer, QTcpSocket } = require('qore:network');
var { NetworkBackend } = require('qore:lognet');

function fail(msg) { console.error("FAIL:", msg); exit(1); }

// Reserve an ephemeral port, then hand it to the backend to listen on.
var reserve = new QTcpServer();
if (!reserve.listen("127.0.0.1", 0)) fail("reserve listen");
var port = reserve.serverPort();
reserve.close();

var nb = new NetworkBackend();
nb.mode = "listen";
nb.host = "127.0.0.1";
nb.port = port;
nb.format = "json";
Log.addBackend(nb);
nb.start();                     // bind now, before the client connects

var received = "";
var client = new QTcpSocket();

client.readyRead.connect(function () {
    received += String(client.readAll());   // QByteArray -> ArrayBuffer -> UTF-8
});

client.connected.connect(function () {
    // Client-side `connected` can precede the server's newConnection; log a
    // turn later so the backend has the client before its deferred flush.
    setTimeout(function () {
        var log = Log.get("srv");
        log.inf("one");
        log.wrn("two");
        log.err("three");
    }, 0);

    setTimeout(function () {
        var lines = received.split("\n").filter(function (s) { return s.length > 0; });
        if (lines.length !== 3)
            fail("expected 3 broadcast records, got " + lines.length + ": " + received);
        var recs = lines.map(function (s) { return JSON.parse(s); });
        var msgs = recs.map(function (o) { return o.msg; }).join(",");
        if (msgs !== "one,two,three")
            fail("wrong/misordered messages: " + msgs);
        if (recs[2].level !== "ERR" || recs[2].cat !== "srv")
            fail("record fields wrong: " + lines[2]);
        console.log("LOGNET_LISTEN_OK");
        exit(0);
    }, 700);
});

client.connectToHost("127.0.0.1", port);

setTimeout(function () { fail("timeout — client received nothing"); }, 4000);
