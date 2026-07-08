#!/usr/bin/env qorejs
// requires: network
// QSslSocket — raw TLS (Python ssl, Node tls). Qt6::Network plugin (Qore.Network).
var t = require("../lib/test");
var { QSslSocket } = require('qore:network');

t.run("QSslSocket: surface + enum mirror", function () {
    // QSsl::SslProtocol mirror (TlsV1_0/1_1 intentionally omitted — deprecated).
    t.ok(QSslSocket.TlsV1_2 !== undefined, "TlsV1_2 enum accessible");
    t.ok(QSslSocket.TlsV1_3 !== undefined, "TlsV1_3 enum accessible");
    t.ok(QSslSocket.AnyProtocol !== undefined, "AnyProtocol enum accessible");
    // QAbstractSocket enum mirror (inherited — quirk #1).
    t.ok(QSslSocket.SslHandshakeFailedError !== undefined, "SslHandshakeFailedError enum");
    t.ok(QSslSocket.UnconnectedState !== undefined, "UnconnectedState enum");

    var s = new QSslSocket();
    t.equal(s.state(), QSslSocket.UnconnectedState, "initial unconnected");
    t.equal(s.isEncrypted(), false, "not encrypted initially");
    t.equal(s.sslErrorsList().length, 0, "no ssl errors before connect");
    t.equal(Object.keys(s.peerCertificate()).length, 0, "empty peer cert before connect");
});

t.run("QSslSocket: protocol + peer-verify round-trip", function () {
    var s = new QSslSocket();
    s.setProtocol(QSslSocket.TlsV1_2);
    t.equal(s.protocol(), QSslSocket.TlsV1_2, "protocol round-trips");
    s.setPeerVerifyMode(QSslSocket.VerifyPeer);
    t.equal(s.peerVerifyMode(), QSslSocket.VerifyPeer, "peer-verify round-trips");
    // Relationship sanity (don't hardcode absolute enum ints).
    t.ok(QSslSocket.VerifyPeer !== QSslSocket.QueryPeer, "VerifyPeer != QueryPeer");
});

t.run("QSslSocket: ignoreSslErrors + bad cert/key files", function () {
    var s = new QSslSocket();
    s.ignoreSslErrors();  // must not throw
    t.equal(s.setLocalCertificateFromFile("/nonexistent/cert.pem"), false, "missing cert → false");
    t.equal(s.setPrivateKeyFromFile("/nonexistent/key.pem"), false, "missing key → false");
});

t.run("QSslSocket: connect to dead port fails cleanly", function () {
    var s = new QSslSocket();
    s.connectToHostEncrypted("127.0.0.1", 1);  // privileged, no listener
    var ok = s.waitForEncrypted(1500);
    t.equal(ok, false, "no encrypted handshake on dead port");
    t.equal(s.isEncrypted(), false, "still not encrypted");
    // Refused → ConnectionRefusedError; filtered → SocketTimeoutError. Either is fine.
    t.ok(s.error() !== 0 || s.errorString().length > 0, "failure surfaced via error/errorString");
    s.abort();  // release the tracker on the timeout path
});

t.summary();
