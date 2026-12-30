#!/usr/bin/env qorejs
// requires: httpserver
// WebSocketDevice, a QIODevice over the binary messages of a WebSocket, as the `ttyDevice` of a
// Screen needs one. The bytes have no message borders; text messages do not arrive here; when the
// other end closes, readChannelFinished says so.
var { HttpServer, WebSocket } = require('qore:httpserver');

function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

function str(buf) { return String(buf); }   // ArrayBuffer -> UTF-8

var server = new HttpServer();

var srvDev = null;
var srvSeen = "";
var srvFinished = false;

server.ws('/dev', function (ws) {
    srvDev = ws.device();
    // Text on the same socket must NOT land in the byte stream.
    ws.message.connect(function (text) {
        assert(text === 'control', 'server got the text control frame: ' + text);
        finish('text stays off the device');
    });
    srvDev.readyRead.connect(function () {
        srvSeen += str(srvDev.readAllBytes());
        if (srvSeen === 'abcdef') {
            finish('two sends concatenate into one stream');
            srvDev.writeBytes('pong-bytes');      // device -> client, binary
        }
    });
    srvDev.readChannelFinished.connect(function () {
        if (srvFinished) return;
        srvFinished = true;
        finish('peer close surfaces as readChannelFinished');
    });
});

var port = server.listen('127.0.0.1', 0);
assert(port > 0, 'listen returned a port');

var done = 0, total = 4;
function finish(label) {
    console.log('  ok:', label);
    if (++done === total) { console.log('OK: httpserver_wsdevice'); exit(0); }
}

var c = new WebSocket();
var cdev = c.device();

c.connected.connect(function () {
    // Two writes through the QIODevice API -> two binary messages the peer
    // concatenates. Plus a text frame that must bypass the device entirely.
    cdev.writeBytes('abc');
    cdev.writeBytes('def');
    c.send('control');
});

cdev.readyRead.connect(function () {
    var got = str(cdev.readAllBytes());
    assert(got === 'pong-bytes', 'client device read: ' + got);
    finish('device -> device round trip');
    c.close(1000, 'done');
});

c.open('ws://127.0.0.1:' + port + '/dev');

setTimeout(function () {
    console.error('FAIL: timed out (' + done + '/' + total + ' done)');
    exit(1);
}, 8000);
