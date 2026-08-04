#!/usr/bin/env qorejs
// requires: network
// Helper for test-rtt-cli-tap.sh — an RTT channel pipe that FEEDS a known byte
// sequence, standing in for `openocd rtt server start <port> <channel>` with a
// chatty device behind it.
//
// It must run in its OWN process: `tap` is asserted byte-exact against a file,
// so the producer has to be outside the process under test (and a QTcpServer in
// the same process would retain the EventTracker anyway — see rtt-fake-server.js).
//
// argv[1] = path to write the reference copy of the payload to. The captured
// file must be identical to it, which is the whole claim `tap` exists to make.
//
// Prints the bound port on the first line, then serves until killed.
var { QTcpServer } = require("qore:network");

var refPath = argv[1];
if (!refPath) {
    console.error("usage: rtt-fake-feed.js <reference-file>");
    exit(1);
}

// An ANSI-coloured run (Zephyr's log backend colours its records) plus a
// multi-byte UTF-8 sequence that is deliberately CUT between two writes: the
// capture must contain both halves verbatim, with no reassembly, no stripping
// and no replacement character.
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
