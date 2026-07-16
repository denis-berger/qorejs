#!/usr/bin/env qorejs
// requires: network lognet
// Qore.LogNet NetworkBackend (plan §7, step 2): a LogBackend that ships records
// OUT over a socket to a host:port. In-process loopback: a QTcpServer (from
// qore:network) receives what a NetworkBackend (from qore:lognet) sends, so the
// test needs no external listener (nc). Exercises the JSON wire format AND the
// inherited static per-backend filter (a record below the backend's per-category
// minimum must not cross the wire).
var { QTcpServer } = require('qore:network');
var { NetworkBackend } = require('qore:lognet');

function fail(msg) { console.error("FAIL:", msg); exit(1); }

var server = new QTcpServer();
if (!server.listen("127.0.0.1", 0)) fail("server listen");
var port = server.serverPort();

var received = "";

server.newConnection.connect(function () {
    var conn = server.nextPendingConnection();
    conn.readyRead.connect(function () {
        // QByteArray -> ArrayBuffer -> UTF-8 string (CLAUDE.md binary-data note).
        received += String(conn.readAll());
    });
});

// Backend dials the loopback server. Static filter: category "net" min = "wrn",
// so an inf() record is dropped by the backend and never reaches the socket.
var nb = new NetworkBackend();
nb.host = "127.0.0.1";
nb.port = port;
nb.format = "json";
nb.setFilter("net", "wrn");
Log.addBackend(nb);

var log = Log.get("net");
log.inf("DROP_ME_below_filter");   // suppressed by the per-backend filter
log.wrn("KEEP_ME_warning");        // crosses the wire
log.err("KEEP_ME_error");          // crosses the wire

// Give the async connect + deferred flush + loopback delivery time to settle.
setTimeout(function () {
    var lines = received.split("\n").filter(function (s) { return s.length > 0; });
    if (lines.length !== 2)
        fail("expected 2 records over the wire, got " + lines.length + ": " + received);

    var recs = lines.map(function (s) { return JSON.parse(s); });
    if (recs[0].msg !== "KEEP_ME_warning" || recs[0].level !== "WRN")
        fail("record 0 wrong: " + lines[0]);
    if (recs[1].msg !== "KEEP_ME_error" || recs[1].level !== "ERR")
        fail("record 1 wrong: " + lines[1]);
    if (recs[0].cat !== "net")
        fail("category not carried: " + lines[0]);
    if (received.indexOf("DROP_ME") !== -1)
        fail("filtered record leaked over the wire");

    console.log("LOGNET_OK");
    exit(0);
}, 900);

setTimeout(function () { fail("timeout — no records received"); }, 4000);
