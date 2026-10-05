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
    assert(req.remoteAddress === '127.0.0.1', 'req.remoteAddress: ' + req.remoteAddress);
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

// Async handler: returns a Promise that settles after a timer. Resolves to a
// status descriptor to prove the async path reuses the sync conversion.
server.get('/slow', function (req) {
    return new Promise(function (resolve) {
        setTimeout(function () {
            resolve({ status: 202, body: 'later', type: 'text/plain' });
        }, 50);
    });
});

// Async handler whose Promise rejects -> 500 (never silent, quirk #17).
server.get('/fail', function (req) {
    return new Promise(function (_, reject) {
        setTimeout(function () { reject(new Error('boom')); }, 20);
    });
});

// Path captures: <arg> placeholders arrive as extra handler args AND req.params.
server.get('/user/<arg>', function (req, id) {
    assert(id === '42', 'capture arg id is 42: ' + id);
    assert(req.params[0] === '42', 'req.params[0] is 42: ' + req.params[0]);
    return 'user ' + id;
});

server.get('/a/<arg>/b/<arg>', function (req, x, y) {
    return { pair: x + '-' + y, params: [req.params[0], req.params[1]] };
});

// Streaming route: writes chunks across event-loop turns via setInterval.
server.stream('GET', '/stream', function (req, res) {
    res.writeHead(200, 'text/plain');
    var n = 0;
    var iv = setInterval(function () {
        res.write('chunk' + n + '\n');
        if (++n === 3) { clearInterval(iv); res.end('done\n'); }
    }, 10);
});

// Streaming route that ends immediately (auto-begin on end).
server.stream('GET', '/stream-quick', function (req, res) {
    res.end('quick');
});

// Streaming route with <arg> captures: extra args after res + req.params.
server.stream('GET', '/feed/<arg>', function (req, res, id) {
    assert(id === 'x9', 'stream capture id is x9: ' + id);
    assert(req.params[0] === 'x9', 'stream req.params[0] is x9: ' + req.params[0]);
    res.end('feed ' + id);
});

// route() rejects a non-function handler.
var bad = false;
try { server.get('/bad', 'not a fn'); } catch (e) { bad = true; }
assert(bad, 'non-function handler rejected');

// Static file serving via serveStatic() (missing-handler fallback).
var root = '/tmp/qorejs-http-static-' + Date.now();
function writeFile(p, content) {
    var f = new QFile(p);
    assert(f.open(QIODevice.WriteOnly), 'open ' + p);
    f.write(content);
    f.close();
}
assert(Fs.mkpath(root + '/sub'), 'mkpath');
writeFile(root + '/index.html', '<h1>home</h1>');
writeFile(root + '/app.css', 'body{}');
writeFile(root + '/sub/page.html', 'nested');
server.serveStatic(root, '/static');
// A single-page-app mount: a browser navigating to a path with no file gets
// the fallback file; anything else still 404s.
server.serveStatic(root, '/app', 'index.html');
// … or a function: the navigation is answered like a route (sync or Promise).
server.serveStatic(root, '/fn', function (req) { return { status: 200, type: 'text/html', body: 'fn ' + req.path }; });
server.serveStatic(root, '/later', function (req) {
    return new Promise(function (resolve) { setTimeout(function () { resolve('later ' + req.path); }, 20); });
});
// Explicit route under the same prefix must win over a same-named file.
writeFile(root + '/override', 'FILE');
server.get('/static/override', function (req) { return 'ROUTE'; });

var port = server.listen('127.0.0.1', 0);
assert(port > 0, 'listen returned a port');

var base = 'http://127.0.0.1:' + port;
var nam = new QNetworkAccessManager();

var done = 0;
var total = 25;
function finish(label) {
    console.log('  ok:', label);
    if (++done === total) { Fs.removeTree(root); console.log('OK: http_server'); exit(0); }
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

(function () {
    var reply = nam.get(new QNetworkRequest(base + '/slow'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 202, '/slow status 202: ' + reply.statusCode());
        assert(reply.readAll().toString() === 'later', '/slow body');
        finish('GET async');
    });
})();

(function () {
    var reply = nam.get(new QNetworkRequest(base + '/fail'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 500, '/fail status 500: ' + reply.statusCode());
        finish('GET async reject');
    });
})();

(function () {
    var reply = nam.get(new QNetworkRequest(base + '/user/42'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 200, '/user status 200');
        assert(reply.readAll().toString() === 'user 42', '/user body');
        finish('GET capture');
    });
})();

(function () {
    var reply = nam.get(new QNetworkRequest(base + '/a/one/b/two'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 200, '/a/b status 200');
        var p = JSON.parse(reply.readAll().toString());
        assert(p.pair === 'one-two', '/a/b pair: ' + p.pair);
        assert(p.params[0] === 'one' && p.params[1] === 'two', '/a/b params');
        finish('GET 2-capture');
    });
})();

(function () {
    var reply = nam.get(new QNetworkRequest(base + '/static/app.css'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 200, '/static/app.css 200: ' + reply.statusCode());
        assert(reply.readAll().toString() === 'body{}', '/static/app.css body');
        finish('static file');
        // Conditional requests: an If-None-Match for the served ETag is a 304
        // with no body; after an edit (new mtime) the same tag is stale.
        var tag = reply.rawHeader('ETag');
        assert(/^"\d+-\d+"$/.test(tag), 'static ETag: ' + tag);
        var req = new QNetworkRequest(base + '/static/app.css');
        req.setRawHeader('If-None-Match', tag);
        var r2 = nam.get(req);
        signalToPromise(r2, 'finished').then(function () {
            assert(r2.statusCode() === 304, 'revalidate 304: ' + r2.statusCode());
            assert(r2.readAll().toString() === '', '304 has no body');
            finish('static revalidate 304');
            writeFile(root + '/app.css', 'body{color:red}');
            // Same size, new mtime: wait past the filesystem's timestamp
            // granularity before asking again.
            setTimeout(function () {
                var req2 = new QNetworkRequest(base + '/static/app.css');
                req2.setRawHeader('If-None-Match', tag);
                var r3 = nam.get(req2);
                signalToPromise(r3, 'finished').then(function () {
                    assert(r3.statusCode() === 200, 'edited file not stale: ' + r3.statusCode());
                    assert(r3.readAll().toString() === 'body{color:red}', 'edited body served');
                    finish('static edit invalidates');
                });
            }, 1200);
        });
    });
})();

(function () {
    var reply = nam.get(new QNetworkRequest(base + '/static/sub/page.html'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 200, '/static nested 200');
        assert(reply.readAll().toString() === 'nested', '/static nested body');
        finish('static nested');
    });
})();

(function () {  // directory -> index.html
    var reply = nam.get(new QNetworkRequest(base + '/static/'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 200, '/static/ index 200');
        assert(reply.readAll().toString() === '<h1>home</h1>', '/static/ index body');
        finish('static index');
    });
})();

(function () {  // missing static file -> 404
    var reply = nam.get(new QNetworkRequest(base + '/static/nope.txt'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 404, '/static missing 404: ' + reply.statusCode());
        finish('static 404');
    });
})();

(function () {  // SPA fallback: a navigation (Accept: text/html) to a missing path
    var req = new QNetworkRequest(base + '/app/deep/link');
    req.setRawHeader('Accept', 'text/html,application/xhtml+xml');
    var reply = nam.get(req);
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 200, '/app deep link 200: ' + reply.statusCode());
        assert(reply.readAll().toString() === '<h1>home</h1>', '/app deep link gets the fallback');
        finish('static spa fallback');
    });
})();

(function () {  // a function fallback renders the page per request
    var req = new QNetworkRequest(base + '/fn/deep?x=1');
    req.setRawHeader('Accept', 'text/html');
    var reply = nam.get(req);
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.readAll().toString() === 'fn /fn/deep', 'function fallback body');
        finish('static spa fallback: function');
    });
})();

(function () {  // … also when it answers with a Promise
    var req = new QNetworkRequest(base + '/later/x');
    req.setRawHeader('Accept', 'text/html');
    var reply = nam.get(req);
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.readAll().toString() === 'later /later/x', 'async function fallback body');
        finish('static spa fallback: Promise');
    });
})();

(function () {  // … and still serves the mount's real files
    var req = new QNetworkRequest(base + '/fn/app.css');
    req.setRawHeader('Accept', 'text/html');
    var reply = nam.get(req);
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.readAll().toString() === 'body{}', 'a file under a function-fallback mount');
        finish('static spa fallback: function leaves files');
    });
})();

(function () {  // … but a missing asset under the same mount is still a 404
    var req = new QNetworkRequest(base + '/app/missing.js');
    req.setRawHeader('Accept', '*/*');
    var reply = nam.get(req);
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 404, '/app missing asset 404: ' + reply.statusCode());
        finish('static spa fallback leaves assets 404');
    });
})();

(function () {  // explicit route wins over a same-named static file
    var reply = nam.get(new QNetworkRequest(base + '/static/override'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.readAll().toString() === 'ROUTE', '/static/override route wins');
        finish('static route precedence');
    });
})();

(function () {
    var reply = nam.get(new QNetworkRequest(base + '/stream'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 200, '/stream 200: ' + reply.statusCode());
        assert(reply.readAll().toString() === 'chunk0\nchunk1\nchunk2\ndone\n',
               '/stream body');
        finish('stream chunks');
    });
})();

(function () {
    var reply = nam.get(new QNetworkRequest(base + '/stream-quick'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 200, '/stream-quick 200');
        assert(reply.readAll().toString() === 'quick', '/stream-quick body');
        finish('stream quick');
    });
})();

(function () {
    var reply = nam.get(new QNetworkRequest(base + '/feed/x9'));
    signalToPromise(reply, 'finished').then(function () {
        assert(reply.statusCode() === 200, '/feed/x9 200: ' + reply.statusCode());
        assert(reply.readAll().toString() === 'feed x9', '/feed body');
        finish('stream capture');
    });
})();

setTimeout(function () {
    console.error('FAIL: timed out (' + done + '/' + total + ' done)');
    exit(1);
}, 8000);
