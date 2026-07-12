#!/usr/bin/env qorejs
// requires: httpserver network
// End-to-end exercise of the Qore.HttpServer binding: register routes covering
// each return shape (string / JSON / status descriptor / 204), then drive each
// through the Qore.Network client and assert status + body. Also checks the
// request object surface (method, path, query, body).
var { HttpServer } = require('qore:httpserver');
var { QNetworkAccessManager, QNetworkRequest } = require('qore:network');

function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var server = new HttpServer();

server.get('/text', function (req) {
    assert(req.method === 'GET', 'req.method is GET');
    assert(req.path === '/text', 'req.path is /text: ' + req.path);
    return 'hello';
});

server.get('/q', function (req) {
    assert(req.query.x === '1', 'req.query.x is 1: ' + req.query.x);
    return 'ok';
});

server.get('/json', function (req) {
    return { value: 42, list: [1, 2] };   // plain object -> JSON
});

server.post('/echo', function (req) {
    assert(req.method === 'POST', 'req.method is POST');
    return { status: 201, body: 'echo: ' + req.body.toString(), type: 'text/plain' };
});

server.del('/r', function (req) {
    return { status: 204 };               // No Content
});

server.get('/missing', function (req) {
    return { status: 404, body: 'nope', type: 'text/plain' };
});

// route() rejects a non-function handler.
var bad = false;
try { server.get('/bad', 'not a fn'); } catch (e) { bad = true; }
assert(bad, 'non-function handler rejected');

var port = server.listen('127.0.0.1', 0);
assert(port > 0, 'listen returned a port');

var base = 'http://127.0.0.1:' + port;
var nam = new QNetworkAccessManager();

var done = 0;
var total = 6;
function finish(label) {
    console.log('  ok:', label);
    if (++done === total) { console.log('OK: http_server'); exit(0); }
}

function onReply(cb) {
    return function (reply) {
        signalToPromise(reply, 'finished').then(function () {
            cb(reply.statusCode(), reply.readAll().toString());
        });
    };
}

(function () {
    var reply = nam.get(new QNetworkRequest(base + '/text'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.error() === 0, '/text no error');
        assert(reply.statusCode() === 200, '/text status 200: ' + reply.statusCode());
        assert(reply.readAll().toString() === 'hello', '/text body');
        finish('GET text');
    });
})();

(function () {
    var reply = nam.get(new QNetworkRequest(base + '/q?x=1'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 200, '/q status 200');
        finish('GET query');
    });
})();

(function () {
    var reply = nam.get(new QNetworkRequest(base + '/json'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 200, '/json status 200');
        var parsed = JSON.parse(reply.readAll().toString());
        assert(parsed.value === 42 && parsed.list.length === 2, '/json body');
        finish('GET json');
    });
})();

(function () {
    var req = new QNetworkRequest(base + '/echo');
    req.setRawHeader('Content-Type', 'text/plain');
    var reply = nam.post(req, 'ping');
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 201, '/echo status 201: ' + reply.statusCode());
        assert(reply.readAll().toString() === 'echo: ping', '/echo body');
        finish('POST echo');
    });
})();

(function () {
    var reply = nam.deleteResource(new QNetworkRequest(base + '/r'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 204, '/r status 204: ' + reply.statusCode());
        finish('DELETE 204');
    });
})();

(function () {
    var reply = nam.get(new QNetworkRequest(base + '/missing'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 404, '/missing status 404: ' + reply.statusCode());
        assert(reply.readAll().toString() === 'nope', '/missing body');
        finish('GET 404');
    });
})();

setTimeout(function () {
    console.error('FAIL: timed out (' + done + '/' + total + ' done)');
    exit(1);
}, 8000);
