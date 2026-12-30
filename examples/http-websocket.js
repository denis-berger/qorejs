#!/usr/bin/env qorejs
// A WebSocket server and a client, both from the plugin httpserver.
//
//   server.ws(path, handler)    calls handler(socket) for each connection
//   new WebSocket()             a client: open(url), and also `connected` and `error`
//
//   socket.send(text | ArrayBuffer), socket.close()
//   socket.message(text), socket.binaryMessage(ArrayBuffer), socket.closed()    signals

var { HttpServer, WebSocket } = require('qore:httpserver');

var server = new HttpServer();

server.ws('/echo', function (ws) {
    console.log('server: client connected on', ws.path());
    ws.message.connect(function (text) {
        console.log('server: recv', JSON.stringify(text));
        ws.send(text.toUpperCase());
    });
    ws.closed.connect(function () {
        console.log('server: client disconnected');
    });
});

var port = server.listen('127.0.0.1', 0);
if (!port) { console.error('failed to listen'); exit(1); }
console.log('WebSocket server listening on ws://127.0.0.1:' + port + '/echo');

var c = new WebSocket();
var messages = ['hello', 'websockets', 'from qorejs'];
var i = 0;

c.connected.connect(function () {
    console.log('client: connected');
    c.send(messages[i]);
});

c.message.connect(function (text) {
    console.log('client: echo ->', text);
    if (++i < messages.length)
        c.send(messages[i]);
    else
        c.close();
});

c.closed.connect(function () {
    console.log('client: closed');
    server.close();
    exit(0);
});

c.error.connect(function (reason) {
    console.error('client: error', reason);
    exit(1);
});

c.open('ws://127.0.0.1:' + port + '/echo');
