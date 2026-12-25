#!/usr/bin/env qorejs
// requires: httpserver network
// Regression: a binding holding a LIVE async resource must survive V4 GC even
// when the script drops its last reference to it (lib/qore-core/gc-pin.h).
//
// A binding constructed from JS is JavaScriptOwnership. Before GcPin, a server
// whose JS handle went out of scope was reaped by the next GC pass: the
// listener closed, and every child socket wrapper was deleted WITHOUT emitting
// `closed` — so a JS closure still holding one threw a TypeError on the next
// send(), and that throw, escaping a NOTIFY handler, wedged V4 signal->JS
// dispatch for the whole process. That is the chain behind the multi-client
// state-seam failure in plans/009-tui-remote.md §10.5a: `--serve-state`'s server is
// a local of main(), so it was collectable the moment main() returned.
//
// Each case here drops the handle, forces `gc()`, and asserts the resource is
// still live. Without the fix, all three fail.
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
