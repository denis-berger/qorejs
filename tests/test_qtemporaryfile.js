#!/usr/bin/env qorejs
var t = require("../lib/test");

t.run("type check", function () {
    t.equal(typeof QTemporaryFile, "function", "QTemporaryFile is constructible");
});

t.run("open / fileName / close", function () {
    var f = new QTemporaryFile();
    t.ok(f.open(), "open() succeeds");
    var name = f.fileName();
    t.ok(typeof name === "string" && name.length > 0, "fileName non-empty after open");
    t.ok(f.isOpen(), "isOpen after open");
    f.close();
    t.ok(!f.isOpen(), "closed after close");
    f.remove();
});

t.run("write / seek / readAll round-trip", function () {
    var f = new QTemporaryFile();
    t.ok(f.open(), "open");
    f.write(new Uint8Array([72, 101, 108, 108, 111]).buffer);   // "Hello"
    f.seek(0);
    var data = f.readAll().toString();
    t.equal(data, "Hello", "readAll after seek");
    f.close();
    f.remove();
});

t.run("readLine", function () {
    var f = new QTemporaryFile();
    t.ok(f.open(), "open");
    // Write using QTextStream so lines are proper
    var ts = new QTextStream(f);
    ts.write("alpha\n");
    ts.write("beta\n");
    ts.flush();
    f.seek(0);
    t.equal(f.readLine().toString(), "alpha\n", "readLine 1");
    t.equal(f.readLine().toString(), "beta\n", "readLine 2");
    f.close();
    f.remove();
});

t.run("template name", function () {
    var f = new QTemporaryFile("/tmp/qorejs-test-XXXXXX");
    t.ok(f.open(), "open with template");
    var name = f.fileName();
    t.ok(name.indexOf("/tmp/qorejs-test-") === 0, "name matches template prefix");
    f.close();
    f.remove();
});

t.run("autoRemove false — file survives explicit close", function () {
    var f = new QTemporaryFile();
    t.ok(f.open(), "open");
    f.setAutoRemove(false);
    var path = f.fileName();
    f.close();
    var check = new QFile(path);
    t.ok(check.exists(), "file still exists after close with autoRemove=false");
    check.remove();
});

t.run("size and pos", function () {
    var f = new QTemporaryFile();
    t.ok(f.open(), "open");
    f.write(new Uint8Array([1, 2, 3]).buffer);
    t.equal(f.size(), 3, "size 3");
    t.equal(f.pos(), 3, "pos at end");
    f.seek(1);
    t.equal(f.pos(), 1, "pos after seek");
    f.close();
    f.remove();
});

t.summary();
