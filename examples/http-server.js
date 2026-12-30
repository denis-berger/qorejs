#!/usr/bin/env qorejs
// An HTTP server, and requests to it from the same script.
//
// What a handler returns:
//   - string                        -> 200 text/plain
//   - {status, body, headers, type} -> that response
//   - plain object                  -> 200 application/json
//   - undefined/null                -> 204
//   - a Promise of one of these     -> later; rejected, it is a 500
//
// Needs the plugins httpserver and network.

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
    // An ArrayBuffer, whose toString() is UTF-8.
    return { status: 201, body: 'echo: ' + req.body.toString(), type: 'text/plain' };
});

server.get('/teapot', function (req) {
    return { status: 418, body: "I'm a teapot" };
});

// Later: here after a timer, or after a request or a query.
server.get('/delayed', function (req) {
    return new Promise(function (resolve) {
        setTimeout(function () { resolve('waited 100ms'); }, 100);
    });
});

// Each <arg> of the path is an argument, and in req.params: always a string.
server.get('/users/<arg>', function (req, id) {
    return { id: id, name: 'user-' + id };
});

// A folder: index.html for the folder itself. A route goes first.
var staticRoot = '/tmp/qorejs-example-static-' + Sys.pid;
Fs.mkpath(staticRoot);
(function () {
    var f = new QFile(staticRoot + '/hello.txt');
    f.open(QIODevice.WriteOnly); f.write('static hello'); f.close();
})();
server.serveStatic(staticRoot, '/static');

// In pieces, as they come.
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
