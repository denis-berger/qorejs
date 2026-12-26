#!/usr/bin/env qorejs
// requires: network lognet
// Log.Net `line` wire format (plan §7.1 axis 2): the decorated text line
// `[yyyy-MM-dd HH:mm:ss.zzz] [WRN] [cat] msg` (the FileBackend format), as opposed to the
// JSON format covered by test-lognet.js. In-process: a QTcpServer receives what
// a connect-mode NetworkBackend (format="line") sends, and we assert the line
// shape with a regex.
var { QTcpServer } = require('qore:network');
var { NetworkBackend } = require('qore:lognet');

function fail(msg) { console.error("FAIL:", msg); exit(1); }

var server = new QTcpServer();
if (!server.listen("127.0.0.1", 0)) fail("server listen");
var port = server.serverPort();

var received = "";
server.newConnection.connect(function () {
    var conn = server.nextPendingConnection();
    conn.readyRead.connect(function () { received += String(conn.readAll()); });
});

var nb = new NetworkBackend();
nb.host = "127.0.0.1";
nb.port = port;
nb.format = "line";
Log.addBackend(nb);

Log.get("net").wrn("careful now");

setTimeout(function () {
    var lines = received.split("\n").filter(function (s) { return s.length > 0; });
    if (lines.length !== 1)
        fail("expected 1 line, got " + lines.length + ": " + received);
    // [yyyy-MM-dd HH:mm:ss.zzz] [WRN] [net] careful now
    var re = /^\[\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3}\] \[WRN\] \[net\] careful now$/;
    if (!re.test(lines[0]))
        fail("line format mismatch: '" + lines[0] + "'");
    console.log("LOGNET_LINE_OK");
    exit(0);
}, 800);

setTimeout(function () { fail("timeout"); }, 4000);
