#!/usr/bin/env qorejs
// requires: network
var { QNetworkAccessManager, QNetworkRequest } = require('qore:network');
// Test QNetworkAccessManager — HTTP GET to a local python HTTP server.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

// Start a trivial HTTP server that serves one response then exits.
// printf ensures \r\n is literal CRLF; Connection: close tells QNAM to not
// keep the connection open, so finished() fires without waiting for the peer.
var server = new QProcess();
server.setProcessChannelMode(QProcess.ForwardedChannels);
server.start("/bin/sh", ["-c",
    "printf 'HTTP/1.1 200 OK\\r\\nContent-Length: 11\\r\\nConnection: close\\r\\n\\r\\nHello HTTP!' | " +
    "socat TCP-LISTEN:18732,reuseaddr STDIN"
]);
var serverUp = server.waitForStarted(3000);
assert(serverUp, "http server started");

setTimeout(function () {
    var nam = new QNetworkAccessManager();
    var req = new QNetworkRequest("http://127.0.0.1:18732/");

    var reply = nam.get(req);
    assert(reply !== null, "reply created");

    signalToPromise(reply, "finished").then(function () {
        assert(reply.error() === 0, "no error: got " + reply.error());
        var body = reply.readAll().toString();
        assert(body === "Hello HTTP!", "http body: got '" + body + "'");
        exit(0);
    });
}, 200);
