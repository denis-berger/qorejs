#!/usr/bin/env qorejs
// requires: httpserver
// The client WebSocket: what send() reports, typed arrays, the message limit, a
// second open(), and the bytes still unsent (plans/030-global-review.md, R3-9,
// R3-13, R3-21, R1-14).
var H = require("qore:httpserver"), srv = new H.HttpServer(), failed = false, seen = [];
function check(name, got, want) {
    var ok = JSON.stringify(got) === JSON.stringify(want);
    if (!ok) failed = true;
    print(ok ? "  ok: " + name : "FAIL: " + name + ": got " + JSON.stringify(got) + ", want " + JSON.stringify(want));
}
var serverSide = null, opened = 0, gone = [];
srv.ws("/", function (w) {
    var id = ++opened;
    serverSide = w;
    w.message.connect(function (t) { seen.push("text " + t) });
    w.binaryMessage.connect(function (b) { if (b.byteLength < 10) seen.push("bytes " + Array.from(new Uint8Array(b))) });
    w.closed.connect(function () { gone.push(id) });
});
var port = srv.listen("127.0.0.1", 0), url = "ws://127.0.0.1:" + port + "/";
setTimeout(function () { print("FAIL: timeout"); exit(1) }, 10000);

var c = new H.WebSocket(), closed = 0, onUp = null, codes = [];
c.closed.connect(function (code) { closed++; codes.push(code) });
c.connected.connect(function () { onUp() });
check("default limit", c.maxAllowedIncomingMessageSize(), 32 << 20);
check("send() before open()", c.send("lost"), 0);

onUp = function () {
    var bytes = new Uint8Array([1, 2, 3, 4]);
    check("send() returns what went out", [c.send("abc") > 0, c.send(bytes.buffer) > 0, c.send(bytes.subarray(1, 3)) > 0,
                                           serverSide.send(new Uint8Array([9])) > 0], [true, true, true, true]);
    setTimeout(function () {
        check("text, buffer, view", seen, ["text abc", "bytes 1,2,3,4", "bytes 2,3"]);
        onUp = second;
        c.open(url);                    // while the first connection is still up
        check("open() again closes the first", closed, 1);
    }, 100);
};
function second() {
    setTimeout(function () {
        check("the server saw the first one go", gone, [1]);
        var big = new ArrayBuffer(8 << 20);
        c.send(big);
        check("bytesToWrite() counts the unsent", c.bytesToWrite() > 1 << 20, true);
        var written = 0;
        c.bytesWritten.connect(function (n) { written += n });
        setTimeout(function () {
            check("then it is gone", [c.bytesToWrite(), written >= 8 << 20], [0, true]);
            c.setMaxAllowedIncomingMessageSize(1000);
            onUp = function () {};
            serverSide.send("x".repeat(1001));
            setTimeout(function () {
                check("a message over the limit ends it", [closed, codes[1]], [2, 1009]);
                check("send() afterwards", c.send("lost"), 0);
                exit(failed ? 1 : 0);
            }, 200);
        }, 400);
    }, 100);
}
c.open(url);
