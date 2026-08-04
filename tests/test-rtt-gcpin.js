#!/usr/bin/env qorejs
// requires: jlink network
// Regression: an OPEN RttSession must survive V4 GC even when the script's last
// reference to it is dropped — the failure lib/qore-core/gc-pin.h documents.
//
// The realistic shape: a caller keeps only the channel objects it wants to bind
// (`var log = session.channel(1)`) and lets the session itself go out of scope.
// A session constructed from JS is JavaScriptOwnership, so without GcPin the
// next gc() reaps it, taking its child channels and its sockets with it — the
// channel handle survives as a JS value but never receives another byte.
var { QTcpServer } = require("qore:network");
var { RttSession } = require("qore:jlink");

function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }
assert(typeof gc === "function", "the engine exposes gc()");

setTimeout(function () { console.error("FAIL: timed out"); exit(1); }, 10000);

var srv = new QTcpServer();
assert(srv.listen("127.0.0.1", 0), "fake rtt server listens");
var peer = null;
srv.newConnection.connect(function () { peer = srv.nextPendingConnection(); });

// The session is unreachable from JS the moment this returns — only the channel
// escapes.
var logCh = (function () {
    var s = new RttSession();
    var ports = {};
    ports[1] = srv.serverPort();
    assert(s.open({ transport: "tcp", host: "127.0.0.1", ports: ports }) === true,
           "open: " + s.errorString);
    return s.channel(1);
})();

var got = "";
logCh.textReceived.connect(function (t) { got += t; });

gc();

setTimeout(function () {
    assert(peer !== null, "the server accepted a connection (socket outlived gc)");
    peer.write("still here\n");
    setTimeout(function () {
        assert(got === "still here\n",
               "data still arrives after gc(), got: " + JSON.stringify(got));
        console.log("test-rtt-gcpin: all pass");
        exit(0);
    }, 150);
}, 150);
