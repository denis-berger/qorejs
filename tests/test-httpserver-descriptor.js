#!/usr/bin/env qorejs
// requires: httpserver
// A route's response descriptor {status, type, headers, body}: `headers` ADDS
// to the response — it used to replace the whole header set, silently dropping
// the Content-Type `type` asked for (found by the WUI login route, whose JSON
// went out untyped beside its Set-Cookie). A Content-Type in `headers` still
// overrides `type`. Read back through XMLHttpRequest, the engine's own client.
var { HttpServer } = require('qore:httpserver');

function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var server = new HttpServer();
server.get('/typed', function () {
    return { status: 201, type: "application/json", headers: { "X-Extra": "1" }, body: "{}" };
});
server.get('/override', function () {
    return { type: "application/json", headers: { "content-type": "text/csv" }, body: "a,b" };
});
var port = server.listen('127.0.0.1', 0);
assert(port > 0, 'listen returned a port');

function get(path, check, next) {
    var x = new XMLHttpRequest();
    x.open("GET", "http://127.0.0.1:" + port + path);
    x.onreadystatechange = function () {
        if (x.readyState !== 4) return;
        check(x);
        next();
    };
    x.send();
}

get('/typed', function (x) {
    assert(x.status === 201, 'status ' + x.status);
    assert(/^application\/json/.test(x.getResponseHeader("Content-Type") || ""),
           'type kept beside headers: ' + x.getResponseHeader("Content-Type"));
    assert(x.getResponseHeader("X-Extra") === "1", 'extra header: ' + x.getResponseHeader("X-Extra"));
    console.log('  ok: type + headers both reach the response');
}, function () {
    get('/override', function (x) {
        assert(x.getResponseHeader("Content-Type") === "text/csv",
               'headers Content-Type overrides type: ' + x.getResponseHeader("Content-Type"));
        console.log('  ok: a Content-Type in headers wins');
    }, function () { console.log('OK: httpserver_descriptor'); exit(0); });
});

setTimeout(function () { console.error("FAIL: timeout"); exit(1); }, 5000);
