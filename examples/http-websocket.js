#!/usr/bin/env qorejs
// A minimal WebSocket server + client, both from the Qore.HttpServer plugin.
//
//   server.ws(path, handler)  registers a WebSocket endpoint. On upgrade the
//   handler is called handler(socket) with a socket exposing:
//     socket.send(text | ArrayBuffer)   send a text or binary frame
//     socket.close()                    close the connection
//     socket.message.connect(fn)        text frame received (fn(text))
//     socket.binaryMessage.connect(fn)  binary frame received (fn(ArrayBuffer))
//     socket.closed.connect(fn)         peer disconnected
//
//   new WebSocket()  is the outbound client — .open(url), .send(...), same
//   signals plus .connected / .error.
//
// Only paths registered via ws() upgrade; everything else stays plain HTTP.
// Requires the httpserver plugin (default ON).

var { HttpServer, WebSocket } = require('qore:httpserver');

var server = new HttpServer();

// Echo endpoint: reply to each text frame in upper case.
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

// Drive it with the client half.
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
