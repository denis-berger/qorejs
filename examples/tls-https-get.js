#!/usr/bin/env qorejs
// A request over TLS by hand, with QSslSocket: how to do any other protocol. For HTTP itself
// http-get.js is shorter.
//
//   qorejs examples/tls-https-get.js [host] [path]

var { QSslSocket } = require('qore:network');

var host = argv[1] || "www.example.com";
var path = argv[2] || "/";

var sock = new QSslSocket();
sock.setPeerVerifyMode(QSslSocket.VerifyPeer);   // validate the chain

sock.encrypted.connect(function () {
    var c = sock.peerCertificate();
    console.log("TLS established: " + host);
    console.log("  peer: " + c.subjectCN);
    console.log("  issuer: " + c.issuerCN + ", expires: " + c.expiryDate);
    sock.write(
        "GET " + path + " HTTP/1.0\r\n" +
        "Host: " + host + "\r\n" +
        "Connection: close\r\n" +
        "User-Agent: qorejs-tls/1.0\r\n\r\n"
    );
});

var buf = "";
sock.readyRead.connect(function () {
    buf += sock.readAll().toString();
});

sock.disconnected.connect(function () {
    var headEnd = buf.indexOf("\r\n\r\n");
    var head = headEnd >= 0 ? buf.substring(0, headEnd) : buf;
    console.log("  " + head.split("\r\n")[0]);   // status line
    console.log("  " + buf.length + " bytes received");
    exit(0);
});

sock.errorOccurred.connect(function () {
    // The server closes when it is done: no mistake. `disconnected` reads the rest.
    if (sock.error() === QSslSocket.RemoteHostClosedError) return;
    console.error("socket error:", sock.errorString());
    exit(1);
});

// The argument of the signal does not arrive in JS: sslErrorsList() has the errors.
sock.sslErrors.connect(function () {
    var errs = sock.sslErrorsList();
    console.error("TLS handshake errors:");
    for (var i = 0; i < errs.length; ++i) console.error("  " + errs[i].errorString);
    exit(1);
});

console.log("connecting (TLS) to " + host + ":443 ...");
sock.connectToHostEncrypted(host, 443);

setTimeout(function () { console.error("timeout"); exit(1); }, 10000);
