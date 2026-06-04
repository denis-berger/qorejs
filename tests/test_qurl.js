#!/usr/bin/env qorejs
var t = require("../lib/test");

t.run("parse full URL", function () {
    var u = new QUrl("https://user:pass@example.com:8080/path?q=1#frag");
    t.ok(u.isValid(), "valid");
    t.equal(u.scheme(), "https", "scheme");
    t.equal(u.host(), "example.com", "host");
    t.equal(u.port(), 8080, "port");
    t.equal(u.path(), "/path", "path");
    t.equal(u.query(), "q=1", "query");
    t.equal(u.fragment(), "frag", "fragment");
    t.equal(u.userName(), "user", "userName");
    t.equal(u.password(), "pass", "password");
    t.equal(u.fileName(), "path", "fileName");
    t.equal(u.authority(), "user:pass@example.com:8080", "authority");
    t.ok(!u.isRelative(), "not relative");
    t.ok(!u.isLocalFile(), "not local file");
    t.ok(!u.isEmpty(), "not empty");
});

t.run("mutations", function () {
    var u = new QUrl("https://example.com");
    u.setScheme("http");
    t.equal(u.scheme(), "http", "setScheme");
    u.setHost("other.com");
    t.equal(u.host(), "other.com", "setHost");
    u.setPort(9090);
    t.equal(u.port(), 9090, "setPort");
});

t.run("empty and invalid", function () {
    var e = new QUrl();
    t.ok(e.isEmpty(), "empty");
    t.ok(!e.isValid(), "empty not valid");

    var bad = new QUrl("::not-valid");
    t.ok(!bad.isValid(), "invalid url");
    t.ok(bad.errorString().length > 0, "has error string");
});

t.run("local file URL", function () {
    var f = new QUrl("file:///tmp/test.txt");
    t.ok(f.isLocalFile(), "isLocalFile");
    t.equal(f.toLocalFile(), "/tmp/test.txt", "toLocalFile");
    t.equal(f.scheme(), "file", "file scheme");
});

t.run("enums", function () {
    t.ok(typeof QUrl.TolerantMode === "number", "TolerantMode");
    t.ok(typeof QUrl.RemoveScheme === "number", "RemoveScheme");
});

t.summary();
