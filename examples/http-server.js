#!/usr/bin/env qorejs
// A minimal HTTP server. Registers GET/JSON/POST/status routes, listens on an
// ephemeral port, then self-fetches each one through the Qore.Network client
// (QNetworkAccessManager) to show a full round-trip.
//
// Handler return values:
//   - string                       -> 200 text/plain
//   - {status, body, headers, type}-> explicit response
//   - plain object                 -> 200 application/json
//   - undefined/null               -> 204
//   - Promise<any-of-the-above>    -> async: connection stays open until it
//                                     settles (a rejected Promise -> 500)
//
// Paths may contain <arg> captures; each arrives as an extra handler arg and on
// req.params (e.g. GET /users/<arg> -> function (req, id) {...}).
//
// server.serveStatic(dir, urlPrefix) serves files for unmatched paths under the
// prefix (explicit routes win; a directory request serves index.html).
//
// server.stream(method, path, handler) gives the handler a chunked responder
// (res.writeHead / res.write / res.end) for incremental streaming responses.
//
// Requires the httpserver + network plugins (both default ON).

var { HttpServer } = require('qore:httpserver');
var { QNetworkAccessManager, QNetworkRequest } = require('qore:network');

var server = new HttpServer();

server.get('/hello', function (req) {
    return 'hello from qorejs';
});

server.get('/json', function (req) {
    return { ok: true, items: [1, 2, 3] };   // plain object -> JSON
});

server.post('/echo', function (req) {
    // req.body is an ArrayBuffer; .toString() gives UTF-8.
    return { status: 201, body: 'echo: ' + req.body.toString(), type: 'text/plain' };
});

server.get('/teapot', function (req) {
    return { status: 418, body: "I'm a teapot" };
});

// Async handler: return a Promise, and the response is sent when it resolves —
// e.g. awaiting a DB query, an outbound fetch, or (here) a timer.
server.get('/delayed', function (req) {
    return new Promise(function (resolve) {
        setTimeout(function () { resolve('waited 100ms'); }, 100);
    });
});

// Path captures: each <arg> placeholder arrives as an extra handler argument
// (and on req.params). Captures are strings.
server.get('/users/<arg>', function (req, id) {
    return { id: id, name: 'user-' + id };
});

// Static file serving: any unmatched path under /static is served from a
// directory (auto-mime; a directory serves index.html). Here we seed a temp dir.
var staticRoot = '/tmp/qorejs-example-static-' + Sys.pid;
Fs.mkpath(staticRoot);
(function () {
    var f = new QFile(staticRoot + '/hello.txt');
    f.open(QIODevice.WriteOnly); f.write('static hello'); f.close();
})();
server.serveStatic(staticRoot, '/static');

// Streaming route: handler(req, res) writes chunks over time (chunked transfer).
server.stream('GET', '/stream', function (req, res) {
    res.writeHead(200, 'text/plain');
    var n = 0;
    var iv = setInterval(function () {
        res.write('tick ' + n + '\n');
        if (++n === 3) { clearInterval(iv); res.end('bye\n'); }
    }, 50);
});

var port = server.listen('127.0.0.1', 0);
if (!port) { console.error('failed to listen'); exit(1); }
console.log('HttpServer listening on http://127.0.0.1:' + port);

var base = 'http://127.0.0.1:' + port;
var nam = new QNetworkAccessManager();

function fetch(method, path, body) {
    var req = new QNetworkRequest(base + path);
    if (method === 'POST')
        req.setRawHeader('Content-Type', 'text/plain');
    var reply = (method === 'POST') ? nam.post(req, body || '')
              : nam.get(req);
    return signalToPromise(reply, 'finished').then(function () {
        return { code: reply.statusCode(), body: reply.readAll().toString() };
    });
}

var pending = 8;
function step() {
    if (--pending === 0) { Fs.removeTree(staticRoot); server.close(); exit(0); }
}

fetch('GET', '/hello').then(function (r) {
    console.log('GET /hello   ->', r.code, r.body);
    step();
}).then(function () {
    return fetch('GET', '/json');
}).then(function (r) {
    console.log('GET /json    ->', r.code, r.body);
    step();
}).then(function () {
    return fetch('POST', '/echo', 'ping');
}).then(function (r) {
    console.log('POST /echo   ->', r.code, r.body);
    step();
}).then(function () {
    return fetch('GET', '/teapot');
}).then(function (r) {
    console.log('GET /teapot  ->', r.code, r.body);
    step();
}).then(function () {
    return fetch('GET', '/delayed');
}).then(function (r) {
    console.log('GET /delayed ->', r.code, r.body);
    step();
}).then(function () {
    return fetch('GET', '/users/7');
}).then(function (r) {
    console.log('GET /users/7 ->', r.code, r.body);
    step();
}).then(function () {
    return fetch('GET', '/static/hello.txt');
}).then(function (r) {
    console.log('GET /static/hello.txt ->', r.code, r.body);
    step();
}).then(function () {
    return fetch('GET', '/stream');
}).then(function (r) {
    console.log('GET /stream  ->', r.code, JSON.stringify(r.body));
    step();
});
