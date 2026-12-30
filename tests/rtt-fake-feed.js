#!/usr/bin/env qorejs
// requires: network
// For test-rtt-cli-tap.sh: an RTT channel, as `openocd rtt server start <port> <channel>`, that
// sends known bytes and writes the same to the file argv[1]. Prints its port and runs until
// killed. Why it is a process of its own: rtt-fake-server.js.
var { QTcpServer } = require("qore:network");

var refPath = argv[1];
if (!refPath) {
    console.error("usage: rtt-fake-feed.js <reference-file>");
    exit(1);
}

// Colours, and a character that is cut between two writes: both halves have to arrive as they are.
//   "\x1b[32mhello\x1b[0m temp 25°C ok ✓\n"
var PAYLOAD = [
    0x1b, 0x5b, 0x33, 0x32, 0x6d,                   // ESC [ 3 2 m
    0x68, 0x65, 0x6c, 0x6c, 0x6f,                   // hello
    0x1b, 0x5b, 0x30, 0x6d, 0x20,                   // ESC [ 0 m SP
    0x74, 0x65, 0x6d, 0x70, 0x20, 0x32, 0x35,       // temp 25
    0xc2, 0xb0,                                     // °
    0x43, 0x20, 0x6f, 0x6b, 0x20,                   // C ok
    0xe2, 0x9c, 0x93,                               // ✓
    0x0a
];
var CUT = 31;   // lands INSIDE the ✓ sequence (between 9C and 93)

function bytes(from, to) { return new Uint8Array(PAYLOAD.slice(from, to)).buffer; }

var ref = new QFile(refPath);
if (!ref.open(QIODevice.WriteOnly)) {
    console.error("FAIL: cannot write " + refPath);
    exit(1);
}
ref.write(bytes(0, PAYLOAD.length));
ref.close();

var srv = new QTcpServer();
if (!srv.listen("127.0.0.1", 0)) {
    console.error("FAIL: fake rtt feed could not listen");
    exit(1);
}

var peers = [];
srv.newConnection.connect(function () {
    var peer = srv.nextPendingConnection();
    peers.push(peer);   // hold it, or the connection is reset
    peer.write(bytes(0, CUT));
    // A separate loop turn, so the halves arrive as two reads rather than being
    // coalesced into one.
    setTimeout(function () { peer.write(bytes(CUT, PAYLOAD.length)); }, 60);
});

console.log(String(srv.serverPort()));
