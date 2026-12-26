#!/usr/bin/env qorejs
// requires: network lognet
// The last records of a process reach a collector over TCP (review finding R12-5), also
// without an event loop, and one that is not there costs a second at most and says so once.
var { QTcpServer } = require("qore:network");
var self = new QFileInfo("/proc/self/exe").canonicalFilePath(), failed = 0, open = 0;
function fail(what) { ++failed; console.error("FAIL: " + what); }

var server = new QTcpServer(), got = {}, conns = [];
if (!server.listen("127.0.0.1", 0)) throw new Error("listen");
server.newConnection.connect(function () {
    var c = server.nextPendingConnection();
    conns.push(c);
    c.readyRead.connect(function () {
        String(c.readAll()).split("\n").forEach(l => { var m = l.match(/last words of (.*)/); if (m) got[m[1]] = true; });
    });
});

function child(name, port, code, want) {
    var p = new QProcess(), start = Date.now(), done = false;
    ++open;
    p.finished.connect(function (exitCode) {
        done = true;
        var ms = Date.now() - start, err = String(p.readAllStandardError());
        if (exitCode !== want) fail(name + ": exit code " + exitCode + "\n" + err);
        if (ms > 5000) fail(name + ": took " + ms + " ms");
        if (!port && (err.match(/NetworkBackend/g) || []).length !== 2) fail(name + ": says\n" + err);
        // The bytes may still be on their way.
        setTimeout(function () {
            if (port && !got[name]) fail(name + ": the last record did not arrive\n" + err);
            if (--open) return;
            if (!failed) print("OK");
            exit(failed ? 1 : 0);
        }, 200);
    });
    p.start(self, ["-e", "var { NetworkBackend } = require('qore:lognet'); var nb = new NetworkBackend();"
        + "nb.host = '127.0.0.1'; nb.port = " + (port || 1) + "; Log.addBackend(nb); var log = Log.get('n');"
        + "function last() { log.err('last words of " + name + "'); }" + code]);
}
var port = server.serverPort();
child("exit", port, "last(); exit(3);", 3);
child("later", port, "log.inf('first'); setTimeout(() => { last(); exit(4); }, 200);", 4);
child("quit", port, "last();", 0);
child("throw", port, "last(); throw new Error('x');", 1);
child("nobody", 0, "last(); exit(5);", 5);
setTimeout(function () { fail("timeout"); exit(1); }, 30000);
