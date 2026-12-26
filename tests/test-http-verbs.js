#!/usr/bin/env qorejs
// requires: network httpserver
// Every method and every number of placeholders of an HttpServer route, and the rest of
// QNetworkAccessManager and its reply (plans/030-global-review.md, R14-21).
var N = require("qore:network"), H = require("qore:httpserver"), t = require("../lib/test.js");
var server = new H.HttpServer(), nam = new N.QNetworkAccessManager();

["get", "post", "put", "patch", "options", "del", "head"].forEach(function (m) {
    server[m]("/verb", function (req) { return m + ":" + req.body.toString(); });
});
for (var n = 1; n <= 8; n++)
    server.get("/n" + n + "/<arg>".repeat(n), function () { return Array.prototype.slice.call(arguments, 1).join(); });
t.throws(function () { server.get("/n9" + "/<arg>".repeat(9), function () { return ""; }); }, "nine placeholders");
var base = "http://127.0.0.1:" + server.listen("127.0.0.1", 0);

// The answer to `verb` of QNetworkAccessManager; `look` sees the reply first.
function ask(verb, path, body, look) {
    return new Promise(function (resolve) {
        var request = new N.QNetworkRequest(base + path);
        var reply = body === undefined ? nam[verb](request) : nam[verb](request, body);
        reply.finished.connect(function () { resolve(reply); });
        if (look) look(reply);
    });
}
function curl(method) {
    var p = new QProcess();
    p.start("curl", ["-s", "-m", "5", "-X", method, "-d", "abc", base + "/verb"]);
    return signalToPromise(p, "finished").then(function () { return p.readAllStandardOutput().toString(); });
}
function check(name, fn) { return function (value) { t.run(name, function () { fn(value); }); }; }

var chain = ask("put", "/verb", "xyz").then(check("put", function (r) {
    t.equal(r.statusCode(), 200);
    t.equal(r.attribute(N.QNetworkRequest.HttpStatusCodeAttribute), 200);
    t.ok(r.hasRawHeader("Content-Length") && !r.hasRawHeader("X-Nothing"));
    t.equal(r.rawHeader("Content-Length"), "7");
    t.equal(r.bytesAvailable(), 7);
    t.equal(r.read(3).toString() + "," + r.readAll().toString(), "put,:xyz");
    r.close();
})).then(function () { return ask("post", "/verb", new Uint8Array([65, 66])); }).then(check("post", function (r) {
    t.equal(r.readAll().toString(), "post:AB");
})).then(function () { return ask("deleteResource", "/verb"); }).then(check("delete", function (r) {
    t.equal(r.readAll().toString(), "del:");
})).then(function () { return ask("head", "/verb"); }).then(check("head", function (r) {
    t.equal(r.statusCode(), 200);
    t.equal(r.readAll().byteLength, 0);
})).then(function () { return ask("get", "/verb", undefined, function (r) { r.abort(); }); }).then(check("abort", function (r) {
    t.equal(r.error(), N.QNetworkReply.OperationCanceledError);
    t.ok(r.errorString().length > 0);
}));
for (var i = 1; i <= 8; i++) (function (i) {
    var values = ["a", "b%20c", "d", "e", "f", "g", "h", "i"].slice(0, i);
    chain = chain.then(function () { return ask("get", "/n" + i + "/" + values.join("/")); })
        .then(check(i + " placeholders", function (r) {
            t.equal(r.readAll().toString(), values.join().replace("%20", " "));
        }));
})(i);
if (QStandardPaths.findExecutable("curl")) ["PATCH", "OPTIONS"].forEach(function (m) {
    chain = chain.then(function () { return curl(m); })
        .then(check(m, function (out) { t.equal(out, m.toLowerCase() + ":abc"); }));
});
chain.then(function () { t.summary(); }).catch(function (e) { console.error("FAIL: " + e); exit(1); });
setTimeout(function () { console.error("FAIL: no answer"); exit(1); }, 20000);
