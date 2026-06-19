#!/usr/bin/env qorejs
var t = require("../lib/test");

t.run("type check", function () {
    t.equal(typeof QTemporaryDir, "function", "QTemporaryDir is constructible");
});

t.run("default constructor", function () {
    var d = new QTemporaryDir();
    t.ok(d.isValid(), "isValid");
    var p = d.path();
    t.ok(typeof p === "string" && p.length > 0, "path non-empty");
    t.ok(p[0] === "/", "path is absolute");
    d.remove();
});

t.run("template path constructor", function () {
    var d = new QTemporaryDir("/tmp/qorejs-test-XXXXXX");
    t.ok(d.isValid(), "isValid with template");
    t.ok(d.path().indexOf("/tmp/qorejs-test-") === 0, "path matches template prefix");
    d.remove();
});

t.run("filePath", function () {
    var d = new QTemporaryDir();
    t.ok(d.isValid(), "isValid");
    var fp = d.filePath("test.txt");
    t.ok(fp.indexOf(d.path()) === 0, "filePath starts with dir path");
    t.ok(fp.indexOf("test.txt") >= 0, "filePath contains filename");
    d.remove();
});

t.run("autoRemove default true", function () {
    var d = new QTemporaryDir();
    t.ok(d.autoRemove(), "autoRemove defaults to true");
});

t.run("autoRemove false — dir survives explicit close, remove() cleans up", function () {
    var d = new QTemporaryDir();
    t.ok(d.isValid(), "isValid");
    d.setAutoRemove(false);
    t.ok(!d.autoRemove(), "autoRemove set to false");
    var path = d.path();
    var dirCheck = new QDir(path);
    t.ok(dirCheck.exists(), "dir exists");
    // remove() should recursively delete even with autoRemove=false
    t.ok(d.remove(), "remove() returns true");
    t.ok(!dirCheck.exists(), "dir gone after remove");
});

t.run("remove", function () {
    var d = new QTemporaryDir();
    t.ok(d.isValid(), "isValid before remove");
    var path = d.path();
    d.remove();
    var dirCheck = new QDir(path);
    t.ok(!dirCheck.exists(), "dir gone after remove");
});

t.summary();
