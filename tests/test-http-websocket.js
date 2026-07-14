#!/usr/bin/env qorejs
// requires: httpserver
// End-to-end WebSocket exercise of Qore.HttpServer: an echo endpoint via
// server.ws(), driven by the client WebSocket wrapper from the same plugin.
// Verifies text + binary round-trips, ping/pong, and close codes.
var { HttpServer, WebSocket } = require('qore:httpserver');

function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var server = new HttpServer();

var serverClose = null;   // captured from the server-side closed signal

// Echo endpoint: uppercase text, and echo binary verbatim. Pings are answered
// automatically by the WebSocket protocol (no handler work needed).
server.ws('/echo', function (ws) {
    assert(ws.path() === '/echo', 'server ws path is /echo: ' + ws.path());
    ws.message.connect(function (text) { ws.send(text.toUpperCase()); });
    ws.binaryMessage.connect(function (buf) { ws.send(buf); });
    ws.closed.connect(function (code, reason) {
        serverClose = { code: code, reason: reason };
        finish('server closed code');
    });
});

var port = server.listen('127.0.0.1', 0);
assert(port > 0, 'listen returned a port');
var base = 'ws://127.0.0.1:' + port;

var done = 0, total = 5;
function finish(label) {
    console.log('  ok:', label);
    if (label === 'server closed code') {
        assert(serverClose.code === 4001, 'server saw close code 4001: ' + serverClose.code);
        assert(serverClose.reason === 'bye', 'server saw reason bye: ' + serverClose.reason);
    }
    if (++done === total) { console.log('OK: http_websocket'); exit(0); }
}

(function () {
    var c = new WebSocket();
    var gotText = false, gotBinary = false;
    c.connected.connect(function () { c.send('hello'); });
    c.message.connect(function (text) {
        assert(text === 'HELLO', 'text echo uppercased: ' + text);
        finish('ws text echo');
        gotText = true;
        c.send(new Uint8Array([1, 2, 3, 4]).buffer);   // -> binary frame
    });
    c.binaryMessage.connect(function (buf) {
        assert(gotText, 'binary arrives after text');
        var view = new Uint8Array(buf);
        assert(view.length === 4 && view[0] === 1 && view[3] === 4,
               'binary echo verbatim: ' + view.length);
        finish('ws binary echo');
        gotBinary = true;
        c.ping('p');                                    // -> auto pong
    });
    c.pong.connect(function (ms) {
        assert(gotBinary, 'pong after binary');
        assert(ms >= 0, 'pong round-trip ms is a number: ' + ms);
        finish('ws pong');
        c.close(4001, 'bye');                           // custom close code
    });
    c.closed.connect(function (code, reason) {
        finish('ws closed');
    });
    c.open(base + '/echo');
})();

setTimeout(function () {
    console.error('FAIL: timed out (' + done + '/' + total + ' done)');
    exit(1);
}, 8000);
