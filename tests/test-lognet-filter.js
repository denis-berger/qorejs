#!/usr/bin/env qorejs
// requires: network lognet
// Qore.LogNet listen-role per-connection filter (plan §7, step 4): a client can
// send a newline-framed JSON control line to narrow what IT receives, without
// affecting other clients or the static backend filter. Here the client
// subscribes to ONLY the "net" category ({"default":"off","filters":{"net":
// "dbg"}}); records in "sys" must not reach it, records in "net" must. In-
// process: NetworkBackend listens, a QTcpSocket client (qore:network) connects,
// sends the control line, then we log to both categories and assert.
var { QTcpServer, QTcpSocket } = require('qore:network');
var { NetworkBackend } = require('qore:lognet');

function fail(msg) { console.error("FAIL:", msg); exit(1); }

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
nb.start();

var received = "";
var client = new QTcpSocket();
client.readyRead.connect(function () { received += String(client.readAll()); });

client.connected.connect(function () {
    // Subscribe to only the "net" category: drop everything by default, allow
    // net at any level.
    client.write('{"default":"off","filters":{"net":"dbg"}}\n');

    // Let the server parse the control line before logging.
    setTimeout(function () {
        Log.get("net").inf("net_visible");
        Log.get("sys").err("sys_hidden");   // high severity, but wrong category
        Log.get("net").wrn("net_visible2");

        setTimeout(function () {
            var lines = received.split("\n").filter(function (s) { return s.length > 0; });
            var recs = lines.map(function (s) { return JSON.parse(s); });
            var cats = recs.map(function (o) { return o.cat; });
            if (received.indexOf("sys_hidden") !== -1)
                fail("sys record leaked past the per-connection filter: " + received);
            if (cats.length !== 2 || cats[0] !== "net" || cats[1] !== "net")
                fail("expected 2 net records, got: " + received);
            console.log("LOGNET_FILTER_OK");
            exit(0);
        }, 700);
    }, 250);
});

client.connectToHost("127.0.0.1", port);

setTimeout(function () { fail("timeout"); }, 4000);
