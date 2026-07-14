#!/usr/bin/env qorejs
// requires: httpserver network
// HTTPS exercise of Qore.HttpServer: generate a throwaway self-signed cert,
// listenTls() on it, then GET /secure over a raw QSslSocket (verification off,
// self-signed) and assert the response body.
var { HttpServer } = require('qore:httpserver');
var { QSslSocket } = require('qore:network');

function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var dir = '/tmp/qorejs-http-tls-' + Date.now();
assert(Fs.mkpath(dir), 'mkpath');
var certFile = dir + '/cert.pem';
var keyFile = dir + '/key.pem';

// Generate a self-signed cert + key with openssl (synchronous).
var gen = new QProcess();
gen.start('openssl', ['req', '-x509', '-newkey', 'rsa:2048', '-nodes',
    '-keyout', keyFile, '-out', certFile, '-days', '1',
    '-subj', '/CN=localhost']);
assert(gen.waitForFinished(15000), 'openssl finished');
assert(gen.exitCode() === 0, 'openssl exit 0 (is openssl installed?)');

var server = new HttpServer();
server.get('/secure', function (req) { return 'secret payload'; });

var port = server.listenTls(certFile, keyFile, '127.0.0.1', 0);
assert(port > 0, 'listenTls returned a port');

var sock = new QSslSocket();
sock.setPeerVerifyMode(0);   // QSslSocket::VerifyNone — accept the self-signed cert
sock.encrypted.connect(function () {
    sock.write('GET /secure HTTP/1.1\r\nHost: localhost\r\n' +
               'Connection: close\r\n\r\n');
});
// The server keeps the connection open, so drive off readyRead and accumulate
// until the body arrives (not disconnect).
var resp = '';
sock.readyRead.connect(function () {
    resp += sock.readAll().toString();
    if (resp.indexOf('secret payload') === -1)
        return;
    assert(resp.indexOf('200') !== -1, 'status 200 in response: ' + resp.slice(0, 40));
    console.log('  ok: https GET /secure');
    Fs.removeTree(dir);
    server.close();
    console.log('OK: http_tls');
    exit(0);
});
sock.connectToHostEncrypted('127.0.0.1', port);

setTimeout(function () {
    console.error('FAIL: timed out');
    exit(1);
}, 15000);
