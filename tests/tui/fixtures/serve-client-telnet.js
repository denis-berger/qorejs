#!/usr/bin/env qorejs
// Scripted TELNET peer for test-serve-telnet.sh — connects to a --serve host on
// its tcp:// transport and opens the way a stock telnet client does: IAC
// negotiation + NAWS. The host's first-byte sniff must serve it as
// ttyProtocol "telnet" (TelnetTty): the negotiation is answered, the served
// Screen renders at the NAWS size, and a plain 'q' ends the session (the host
// closes the socket — the client's done signal).
//
// argv[1] = port on 127.0.0.1.

var { QTcpSocket } = require('qore:network');

var port = parseInt(argv[1], 10);
if (!port) { print("usage: serve-client-telnet.js <port>"); exit(1); }

function B(arr) { return new Uint8Array(arr).buffer }   // IAC is 0xFF: no JS string
function naws(cols, rows) {
    return B([255, 250, 31, 0, (cols >> 8) & 255, cols & 255,
              (rows >> 8) & 255, rows & 255, 255, 240]);
}
function textOf(ab) {
    var a = new Uint8Array(ab), s = "";
    for (var i = 0; i < a.length; i++) s += String.fromCharCode(a[i]);
    return s;
}

var sock = new QTcpSocket();
var recv = "";
var sawEcho = false, sawMark = false, sentKey = false;

sock.connected.connect(function () {
    // IAC WILL NAWS first (what a telnet client sends), then the size itself.
    sock.write(B([255, 251, 31]));
    sock.write(naws(90, 30));
});

sock.readyRead.connect(function () {
    var raw = new Uint8Array(sock.readAll());
    if (!sawEcho)
        for (var i = 0; i + 2 < raw.length; i++)
            if (raw[i] === 255 && raw[i + 1] === 251 && raw[i + 2] === 1) { sawEcho = true; break; }
    recv += textOf(raw.buffer).replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "");
    if (recv.indexOf("SERVE_MARK") >= 0) sawMark = true;
    if (sawMark && sawEcho && !sentKey) {
        sentKey = true;
        print("TELNET_CLIENT_OK");
        sock.write(B([113]));                       // plain 'q' -> done -> host closes
    }
});

sock.disconnected.connect(function () {
    // The session ended: the host tore it down after `done`.
    print(sentKey ? "TELNET_CLOSED" : "FAIL: closed before the mark");
    exit(sentKey ? 0 : 1);
});

sock.connectToHost("127.0.0.1", port);
setTimeout(function () { print("FAIL: client timed out (echo=" + sawEcho + " mark=" + sawMark + ")"); exit(1); }, 5000);
