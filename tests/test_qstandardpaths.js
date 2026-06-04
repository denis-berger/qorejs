#!/usr/bin/env qorejs
var t = require("../lib/test");

t.run("type check", function () {
    t.equal(typeof QStandardPaths, "object", "QStandardPaths is a singleton object");
    t.equal(typeof QStandardPaths.writableLocation, "function", "writableLocation callable");
});

t.run("enum constants", function () {
    t.equal(typeof QStandardPaths.HomeLocation, "number", "HomeLocation");
    t.equal(typeof QStandardPaths.TempLocation, "number", "TempLocation");
    t.equal(typeof QStandardPaths.CacheLocation, "number", "CacheLocation");
    t.equal(typeof QStandardPaths.AppConfigLocation, "number", "AppConfigLocation");
    t.equal(typeof QStandardPaths.GenericDataLocation, "number", "GenericDataLocation");
    t.equal(typeof QStandardPaths.LocateFile, "number", "LocateFile");
    t.equal(typeof QStandardPaths.LocateDirectory, "number", "LocateDirectory");
});

t.run("writableLocation", function () {
    var home = QStandardPaths.writableLocation(QStandardPaths.HomeLocation);
    t.ok(home.length > 0 && home[0] === "/", "HomeLocation starts with /");
    var tmp = QStandardPaths.writableLocation(QStandardPaths.TempLocation);
    t.ok(tmp.length > 0, "TempLocation non-empty");
});

t.run("displayName", function () {
    var name = QStandardPaths.displayName(QStandardPaths.DocumentsLocation);
    t.ok(typeof name === "string" && name.length > 0, "displayName non-empty");
});

t.run("standardLocations", function () {
    var locs = QStandardPaths.standardLocations(QStandardPaths.GenericDataLocation);
    t.ok(typeof locs.length === "number" && locs.length > 0, "standardLocations non-empty");
});

t.run("findExecutable", function () {
    var sh = QStandardPaths.findExecutable("sh");
    t.ok(typeof sh === "string" && sh.length > 0, "findExecutable(sh) resolves");
});

t.summary();
