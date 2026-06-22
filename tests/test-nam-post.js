#!/usr/bin/env qorejs
// requires: network
var { QNetworkAccessManager, QNetworkRequest } = require('qore:network');
// Test QNetworkAccessManager: POST with body, error handling (connection
// refused), and bad-argument rejection.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var done = 0;
function finish(label) {
    console.log("  ok:", label);
    if (++done === 3) { console.log("OK: nam_post"); exit(0); }
}

// --- 1. POST with body ---
(function () {
    var server = new QProcess();
    server.start("/bin/sh", ["-c",
        "printf 'HTTP/1.1 201 Created\\r\\nContent-Length: 7\\r\\nConnection: close\\r\\n\\r\\nCreated' | " +
        "socat TCP-LISTEN:18742,reuseaddr STDIN"
    ]);
    assert(server.waitForStarted(3000), "POST server started");

    setTimeout(function () {
        var nam = new QNetworkAccessManager();
        var req = new QNetworkRequest("http://127.0.0.1:18742/");
        req.setRawHeader("Content-Type", "application/json");
        var reply = nam.post(req, '{"x":1}');
        signalToPromise(reply, "finished").then(function () {
            assert(reply.error() === 0, "no error: got " + reply.error());
            assert(reply.statusCode() === 201, "status 201: got " + reply.statusCode());
            var body = reply.readAll().toString();
            assert(body === "Created", "POST body: got '" + body + "'");
            server.terminate();
            finish("post with body");
        });
    }, 200);
})();

// --- 2. Connection refused → errorOccurred ---
(function () {
    var nam = new QNetworkAccessManager();
    var req = new QNetworkRequest("http://127.0.0.1:18743/");
    var reply = nam.get(req);
    reply.errorOccurred.connect(function () {
        assert(reply.error() !== 0, "error code non-zero: got " + reply.error());
        finish("connection refused");
    });
})();

// --- 3. Bad argument → null return (TypeError thrown in engine) ---
(function () {
    var nam = new QNetworkAccessManager();
    var f = new QFile("/dev/null");  // a QObject, but not a JsNetworkRequest
    var result;
    try {
        result = nam.get(f);
    } catch (e) {
        // TypeError propagated as catchable JS exception — also acceptable.
        assert(e.toString().indexOf("TypeError") >= 0,
               "caught TypeError: " + e);
        finish("bad argument rejected");
        return;
    }
    assert(result === null || result === undefined,
           "bad argument returns null, got: " + result);
    finish("bad argument rejected");
})();

setTimeout(function () {
    console.error("FAIL: timed out (" + done + "/3 done)");
    exit(1);
}, 8000);
