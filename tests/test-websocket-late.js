#!/usr/bin/env qorejs
// requires: httpserver
// An accepted WebSocket that a script still holds after the end: what is called then does
// nothing. It used to be deleted, and send() threw (plans/030-global-review.md, R15-9).
var H = require("qore:httpserver"), T = require("../lib/test.js"), web = new H.HttpServer();
web.ws("/w", function (ws) {
    ws.closed.connect(function () {
        var from = ws.peerAddress();
        setTimeout(function () {
            T.run("after the end", function () {
                T.equal(from, "127.0.0.1");
                T.equal(ws.send("x"), 0);
                T.equal(ws.send(new ArrayBuffer(3)), 0);
                T.equal(ws.bytesToWrite(), 0);
                T.deepEqual([ws.path(), ws.peerAddress(), Object.keys(ws.requestHeaders())], ["", "", []]);
                ws.ping(); ws.close(); ws.abort();
            });
            ws = null; gc();
            T.summary();
        }, 50);
    });
});
var c = new H.WebSocket();
c.connected.connect(function () { c.close(); });
c.open("ws://127.0.0.1:" + web.listen("127.0.0.1", 0) + "/w");
setTimeout(function () { print("FAIL: timeout"); exit(1); }, 5000);
