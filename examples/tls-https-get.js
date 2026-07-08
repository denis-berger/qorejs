#!/usr/bin/env qorejs
// Raw TLS HTTPS GET — a manual TLS handshake + HTTP/1.0 request over QSslSocket.
// Distinct from examples/http-get.js, which uses the high-level
// QNetworkAccessManager. Showcases Tier-2 #14: connectToHostEncrypted, the
// `encrypted` signal, peerCertificate(), and read/write over the encrypted
// channel. Use this as the template for any non-HTTP TLS protocol.
//
//   qorejs examples/tls-https-get.js [host] [path]
//   qorejs examples/tls-https-get.js www.example.com /
//   qorejs examples/tls-https-get.js example.com /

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
    // A server-side close (HTTP/1.0 "Connection: close") reports
    // RemoteHostClosedError here — expected, not a failure; let the
    // `disconnected` handler finish the read.
    if (sock.error() === QSslSocket.RemoteHostClosedError) return;
    console.error("socket error:", sock.errorString());
    exit(1);
});

// Cert/protocol problems. `sslErrors` here is the SIGNAL (the Q_INVOKABLE is
// `sslErrorsList`, deliberately distinct so it doesn't shadow the signal —
// quirk #13). quirk #3: the signal arg isn't usable across the V4 boundary
// for QList<QSslError>, so re-query via sslErrorsList().
sock.sslErrors.connect(function () {
    var errs = sock.sslErrorsList();
    console.error("TLS handshake errors:");
    for (var i = 0; i < errs.length; ++i) console.error("  " + errs[i].errorString);
    exit(1);
});

console.log("connecting (TLS) to " + host + ":443 ...");
sock.connectToHostEncrypted(host, 443);

setTimeout(function () { console.error("timeout"); exit(1); }, 10000);
