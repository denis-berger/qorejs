#!/usr/bin/env qorejs
// requires: httpserver
// HttpServer.setWebSocketAuth — the upgrade gate (the auth seam both remote
// seams sit on). Refusing here costs nothing downstream: no socket wrapper, no
// engine, no Session is ever created for an unauthenticated peer.
//
// Asserts: the handler sees the handshake headers; a `false` verdict refuses; a
// {status,reason} verdict refuses; a throwing handler refuses (fail closed); an
// accepted peer still gets a working socket, whose requestHeaders() carries the
// same handshake headers the gate saw (how a ws() handler learns WHO the gate
// admitted — the browser session cookie path, plans/020-wui.md §9.9a gap 2).
var { HttpServer, WebSocket } = require('qore:httpserver');

function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var mode = "accept";        // flipped between cases
var odd = { "empty text": "", "text": "no", "zero": 0, "one": 1, "NaN": NaN, "object": {}, "list": [true] };
var sawAuthHeader = null;
var socketSawAuth = null;

var server = new HttpServer();
server.ws('/gate', function (ws) {
    socketSawAuth = ws.requestHeaders()["authorization"];   // Qt lowercases names
    ws.message.connect(function (t) { ws.send("echo:" + t); });
});
server.setWebSocketAuth(function (req) {
    sawAuthHeader = null;
    for (var k in req.headers)
        if (String(k).toLowerCase() === "authorization") sawAuthHeader = req.headers[k];
    if (mode === "throw") throw new Error("boom");
    if (mode === "throw text") throw "boom";
    if (mode === "throw nothing") throw undefined;
    if (mode === "promise") return Promise.resolve(true);
    if (mode === "rejected") return Promise.reject(new Error("boom"));
    if (mode === "error") return new Error("boom");
    if (mode === "null") return null;
    if (mode === "nothing") return;
    if (mode in odd) return odd[mode];
    if (mode === "bad status") return { status: 200 };
    if (mode === "false") return false;
    if (mode === "status") return { status: 401, reason: "nope" };
    return true;
});

var port = server.listen('127.0.0.1', 0);
assert(port > 0, 'listen returned a port');
var url = 'ws://127.0.0.1:' + port + '/gate';

var done = 0, total = 13 + Object.keys(odd).length;
function finish(label) {
    console.log('  ok:', label);
    if (++done === total) { console.log('OK: httpserver_wsauth'); exit(0); }
}

// Each case runs to completion before the next starts — one socket at a time
// keeps `mode` unambiguous.
var cases = [
    function accepted(next) {
        mode = "accept";
        var c = new WebSocket();
        c.connected.connect(function () { c.send("hi"); });
        c.message.connect(function (t) {
            assert(t === "echo:hi", 'accepted peer round trip: ' + t);
            assert(sawAuthHeader === "Bearer s3cret",
                   'handler saw the Authorization header: ' + sawAuthHeader);
            assert(socketSawAuth === "Bearer s3cret",
                   'socket requestHeaders() carries the upgrade headers: ' + socketSawAuth);
            finish('accept + header visibility');
            c.close();
            next();
        });
        c.open(url, { headers: { "Authorization": "Bearer s3cret" } });
    },
    function refusedFalse(next) { refuse("false", 'false verdict refuses', next); },
    function refusedStatus(next) { refuse("status", '{status} verdict refuses', next); },
    function refusedThrow(next) { refuse("throw", 'throwing handler fails closed', next); },
    // Anything that is no answer (plans/030-global-review.md, R3-4).
    function refusedText(next) { refuse("throw text", 'thrown string fails closed', next); },
    function refusedNothing(next) { refuse("throw nothing", 'thrown undefined fails closed', next); },
    function refusedPromise(next) { refuse("promise", 'a Promise is no answer', next); },
    function refusedRejected(next) { refuse("rejected", 'a rejected Promise is no answer', next); },
    function refusedError(next) { refuse("error", 'a returned Error is no answer', next); },
    function refusedNull(next) { refuse("null", 'null refuses', next); },
    function refusedForgotten(next) { refuse("nothing", 'a forgotten return refuses', next); },
    function refusedOdd(next) { refuse("bad status", 'a refusal with a success status still refuses', next); },
    function pathStillWins(next) {
        // An unregistered path is passed to the next verifier (default deny)
        // WITHOUT consulting the auth hook — routing precedence is unchanged.
        mode = "accept";
        var c = new WebSocket();
        var settled = false;
        function bad() {
            if (settled) return;
            settled = true;
            finish('unknown path denied before the auth hook');
            next();
        }
        c.closed.connect(bad);
        c.error.connect(bad);
        c.connected.connect(function () {
            console.error("FAIL: unregistered path accepted the upgrade"); exit(1);
        });
        c.open('ws://127.0.0.1:' + port + '/nope');
    }
];

Object.keys(odd).forEach(function (m) {
    cases.push(function (next) { refuse(m, 'only true accepts: ' + m, next); });
});

function refuse(m, label, next) {
    mode = m;
    var c = new WebSocket();
    var settled = false;
    function gone() {
        if (settled) return;
        settled = true;
        finish(label);
        next();
    }
    c.connected.connect(function () {
        console.error("FAIL: upgrade accepted while mode=" + m); exit(1);
    });
    c.closed.connect(gone);
    c.error.connect(gone);
    c.open(url);
}

(function run(i) {
    if (i >= cases.length) return;
    cases[i](function () { run(i + 1); });
})(0);

setTimeout(function () {
    console.error('FAIL: timed out (' + done + '/' + total + ' done)');
    exit(1);
}, 10000);
