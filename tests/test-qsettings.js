#!/usr/bin/env qorejs
var t = require("../lib/test");

// Use a temp file so each run is hermetic and leaves nothing behind.
var tmp = new QTemporaryFile();
t.ok(tmp.open(), "tmp open");
var iniPath = tmp.fileName();
tmp.close();
// QTemporaryFile keeps the file alive even when closed; remove after test.
var s;

t.run("constructor", function () {
    s = new QSettings(iniPath, QSettings.IniFormat);
    t.ok(typeof s === "object", "instanceof ok");
    t.equal(typeof s.setValue, "function", "setValue callable");
    t.equal(typeof QSettings.IniFormat, "number", "IniFormat enum");
    t.equal(typeof QSettings.NativeFormat, "number", "NativeFormat enum");
    t.equal(typeof QSettings.NoError, "number", "NoError enum");
    t.equal(typeof QSettings.UserScope, "number", "UserScope enum");
});

t.run("setValue/value round-trip", function () {
    s = new QSettings(iniPath, QSettings.IniFormat);
    s.setValue("str", "hello");
    s.setValue("num", 42);
    s.setValue("pi", 3.14);
    s.setValue("flag", true);
    s.sync();

    var s2 = new QSettings(iniPath, QSettings.IniFormat);
    t.equal(s2.value("str"), "hello", "string round-trip");
    t.equal(s2.value("num"), 42, "int round-trip");
    t.ok(Math.abs(s2.value("pi") - 3.14) < 0.001, "double round-trip");
    t.equal(s2.value("flag"), true, "bool round-trip");
});

t.run("contains / remove", function () {
    s = new QSettings(iniPath, QSettings.IniFormat);
    s.setValue("key", "val");
    t.ok(s.contains("key"), "contains existing");
    s.remove("key");
    t.ok(!s.contains("key"), "removed");
});

t.run("defaultValue overload", function () {
    s = new QSettings(iniPath, QSettings.IniFormat);
    var v = s.value("no-such-key", "fallback");
    t.equal(v, "fallback", "default value returned");
});

t.run("groups", function () {
    s = new QSettings(iniPath, QSettings.IniFormat);
    s.beginGroup("server");
    s.setValue("host", "localhost");
    s.setValue("port", 8080);
    s.endGroup();
    s.sync();

    var s2 = new QSettings(iniPath, QSettings.IniFormat);
    s2.beginGroup("server");
    t.equal(s2.value("host"), "localhost", "group/host");
    t.equal(s2.value("port"), 8080, "group/port");
    s2.endGroup();
});

t.run("allKeys / childKeys / childGroups", function () {
    s = new QSettings(iniPath, QSettings.IniFormat);
    s.clear();
    s.setValue("a/x", 1);
    s.setValue("a/y", 2);
    s.setValue("b", 3);
    s.sync();

    var s2 = new QSettings(iniPath, QSettings.IniFormat);
    var all = s2.allKeys();
    t.ok(typeof all.length === "number" && all.length >= 3, "allKeys length");

    s2.beginGroup("a");
    var ck = s2.childKeys();
    t.ok(typeof ck.length === "number" && ck.length === 2, "childKeys in group");
    s2.endGroup();

    var cg = s2.childGroups();
    t.ok(typeof cg.length === "number", "childGroups is array-like");
});

t.run("arrays", function () {
    s = new QSettings(iniPath, QSettings.IniFormat);
    s.beginWriteArray("items");
    for (var i = 0; i < 3; i++) {
        s.setArrayIndex(i);
        s.setValue("name", "item" + i);
    }
    s.endArray();
    s.sync();

    var s2 = new QSettings(iniPath, QSettings.IniFormat);
    var n = s2.beginReadArray("items");
    t.equal(n, 3, "beginReadArray returns count");
    s2.setArrayIndex(0);
    t.equal(s2.value("name"), "item0", "array element 0");
    s2.setArrayIndex(2);
    t.equal(s2.value("name"), "item2", "array element 2");
    s2.endArray();
});

t.run("fileName / isWritable / status", function () {
    s = new QSettings(iniPath, QSettings.IniFormat);
    t.equal(typeof s.fileName(), "string", "fileName is string");
    t.ok(s.isWritable(), "isWritable");
    t.equal(s.status(), QSettings.NoError, "status NoError");
});

tmp.remove();
t.summary();
