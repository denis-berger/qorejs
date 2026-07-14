#!/usr/bin/env qorejs
// requires: httpserver
// End-to-end WebSocket exercise of Qore.HttpServer: an echo endpoint via
// server.ws(), driven by the client WebSocket wrapper from the same plugin.
// Verifies text + binary round-trips and the closed signal.
var { HttpServer, WebSocket } = require('qore:httpserver');

function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var server = new HttpServer();

// Echo endpoint: uppercase text, and echo binary verbatim.
server.ws('/echo', function (ws) {
    assert(ws.path() === '/echo', 'server ws path is /echo: ' + ws.path());
    ws.message.connect(function (text) {
        ws.send(text.toUpperCase());
    });
    ws.binaryMessage.connect(function (buf) {
        ws.send(buf);   // ArrayBuffer -> binary frame
    });
});

// A path with no ws() registration must NOT upgrade.
var port = server.listen('127.0.0.1', 0);
assert(port > 0, 'listen returned a port');
var base = 'ws://127.0.0.1:' + port;

var done = 0, total = 3;
function finish(label) {
    console.log('  ok:', label);
    if (++done === total) { console.log('OK: http_websocket'); exit(0); }
}

// 1 + 2: text then binary round-trip on one connection.
(function () {
    var c = new WebSocket();
    var gotText = false;
    c.connected.connect(function () {
        c.send('hello');
    });
    c.message.connect(function (text) {
        assert(text === 'HELLO', 'text echo uppercased: ' + text);
        finish('ws text echo');
        gotText = true;
        // Now a binary frame.
        var bytes = new Uint8Array([1, 2, 3, 4]).buffer;
        c.send(bytes);
    });
    c.binaryMessage.connect(function (buf) {
        assert(gotText, 'binary arrives after text');
        var view = new Uint8Array(buf);
        assert(view.length === 4 && view[0] === 1 && view[3] === 4,
               'binary echo verbatim: ' + view.length);
        finish('ws binary echo');
        c.close();
    });
    c.closed.connect(function () {
        finish('ws closed');
    });
    c.open(base + '/echo');
})();

setTimeout(function () {
    console.error('FAIL: timed out (' + done + '/' + total + ' done)');
    exit(1);
}, 8000);
