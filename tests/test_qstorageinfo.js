#!/usr/bin/env qorejs
var t = require("../lib/test");

t.run("type check", function () {
    t.equal(typeof QStorageInfo, "function", "QStorageInfo is constructible");
});

t.run("root() returns valid info", function () {
    var si = new QStorageInfo();
    var r = si.root();
    t.ok(r !== null, "root() non-null");
    t.ok(r.isValid(), "root isValid");
    t.ok(r.isReady(), "root isReady");
    t.equal(r.rootPath(), "/", "root rootPath is /");
    t.ok(r.bytesTotal() > 0, "root bytesTotal > 0");
    t.ok(r.bytesAvailable() >= 0, "root bytesAvailable >= 0");
    t.ok(r.bytesAvailable() <= r.bytesTotal(), "bytesAvailable <= bytesTotal");
    t.ok(r.fileSystemType().toString().length > 0, "fileSystemType non-empty");
});

t.run("constructor from path", function () {
    var si = new QStorageInfo("/");
    t.ok(si.isValid(), "/ isValid");
    t.ok(si.bytesTotal() > 0, "/ bytesTotal > 0");
});

t.run("mountedVolumes index API", function () {
    var factory = new QStorageInfo();
    var n = factory.mountedVolumesCount();
    t.ok(n > 0, "mountedVolumesCount > 0");

    // iterate at least the root volume
    var found = false;
    for (var i = 0; i < n; i++) {
        var v = factory.mountedVolume(i);
        t.ok(v !== null, "mountedVolume(" + i + ") non-null");
        if (v.rootPath() === "/") found = true;
    }
    t.ok(found, "root volume found in list");
});

t.run("displayName / name", function () {
    var si = new QStorageInfo("/");
    // name/displayName may be empty on some systems; just check type
    t.ok(typeof si.name() === "string", "name is string");
    t.ok(typeof si.displayName() === "string", "displayName is string");
});

t.run("out-of-range mountedVolume", function () {
    var factory = new QStorageInfo();
    factory.mountedVolumesCount();  // refresh cache
    var bad = factory.mountedVolume(9999);
    t.ok(bad === null || bad === undefined, "out-of-range returns null");
});

t.summary();
