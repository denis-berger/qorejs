#!/usr/bin/env qorejs
// requires: httpserver network
// Something that is still running must not be collected with its last variable
// (lib/qore-core/gc-pin.h). A server would close without a word, and its sockets go without
// `closed`; whoever still has one gets an error on send(). `--serve-state` has its server in a
// variable of main(), which returns.
var { HttpServer } = require('qore:httpserver');
var { QTcpServer, QTcpSocket } = require('qore:network');

function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

assert(typeof gc === "function", "the engine exposes gc()");

// --- 1. HttpServer: bound listener outlives its JS handle ----------------
function makeHttpServer() {
    var s = new HttpServer();
    s.ws('/x', function (ws) { /* never reached in this test */ });
    return s.listen("127.0.0.1", 0);        // `s` unreachable from JS after this
}
var httpPort = makeHttpServer();
assert(httpPort > 0, "HttpServer bound a port");

// --- 2. QTcpServer: same, via the network plugin -------------------------
function makeTcpServer() {
    var s = new QTcpServer();
    assert(s.listen("127.0.0.1", 0), "QTcpServer.listen");
    return s.serverPort();
}
var tcpPort = makeTcpServer();
assert(tcpPort > 0, "QTcpServer bound a port");

// --- 3. QTimer: a running timer whose handle is dropped still fires -------
var timerFired = false;
(function () {
    var t = new QTimer();
    t.interval = 60;
    t.timeout.connect(function () { timerFired = true; });
    t.start();                               // `t` unreachable from JS after this
})();

gc();                                        // the pass that used to reap all three

// --- probe both listeners, then check the timer --------------------------
function probe(port, name, next) {
    var c = new QTcpSocket();
    var done = false;
    c.connected.connect(function () {
        done = true;
        assert(true, name);
        c.abort();
        next();
    });
    c.connectToHost("127.0.0.1", port);
    setTimeout(function () {
        assert(done, name + " (listener was collected by gc)");
    }, 2000);
}

probe(httpPort, "HttpServer still listening after gc()", function () {
    probe(tcpPort, "QTcpServer still listening after gc()", function () {
        setTimeout(function () {
            assert(timerFired, "running QTimer still fired after gc()");
            print("gc-pin: all live resources survived gc()");
            exit(0);
        }, 150);
    });
});
