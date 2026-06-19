#!/usr/bin/env qorejs
var t = require("../lib/test");

t.run("type check", function () {
    t.equal(typeof QSaveFile, "function", "QSaveFile is constructible");
});

t.run("atomic commit — happy path", function () {
    var tmp = new QTemporaryDir();
    t.ok(tmp.isValid(), "tmpdir");
    var path = tmp.filePath("config.txt");

    // Write initial content via QFile so the file pre-exists
    var initial = new QFile(path);
    t.ok(initial.open(QIODevice.WriteOnly), "initial open");
    initial.write(new Uint8Array([79, 108, 100]).buffer);  // "Old"
    initial.close();

    // Atomic overwrite via QSaveFile
    var sf = new QSaveFile(path);
    t.ok(sf.open(QIODevice.WriteOnly), "save open WriteOnly");
    t.ok(sf.isOpen(), "save isOpen");
    sf.write(new Uint8Array([78, 101, 119]).buffer);  // "New"
    t.ok(sf.commit(), "commit succeeds");

    // Verify new content
    var verify = new QFile(path);
    t.ok(verify.open(QIODevice.ReadOnly), "verify open");
    t.equal(verify.readAll().toString(), "New", "new content committed");
    verify.close();

    tmp.remove();
});

t.run("cancelWriting — original preserved", function () {
    var tmp = new QTemporaryDir();
    t.ok(tmp.isValid(), "tmpdir");
    var path = tmp.filePath("data.txt");

    // Write original
    var original = new QFile(path);
    t.ok(original.open(QIODevice.WriteOnly), "orig open");
    original.write(new Uint8Array([79, 75]).buffer);  // "OK"
    original.close();

    // Start a save, write partial data, then cancel
    var sf = new QSaveFile(path);
    t.ok(sf.open(QIODevice.WriteOnly), "save open");
    sf.write(new Uint8Array([66, 65, 68]).buffer);  // "BAD"
    sf.cancelWriting();
    // After cancel, commit should fail / be a no-op
    var commitResult = sf.commit();
    // commit() returns false after cancelWriting
    t.ok(!commitResult, "commit returns false after cancel");

    // Original must be untouched
    var check = new QFile(path);
    t.ok(check.open(QIODevice.ReadOnly), "check open");
    t.equal(check.readAll().toString(), "OK", "original preserved after cancel");
    check.close();

    tmp.remove();
});

t.run("fileName", function () {
    var tmp = new QTemporaryDir();
    var path = tmp.filePath("x.cfg");
    var sf = new QSaveFile(path);
    t.equal(sf.fileName(), path, "fileName matches ctor arg");
    tmp.remove();
});

t.run("write to new file (no pre-existing)", function () {
    var tmp = new QTemporaryDir();
    t.ok(tmp.isValid(), "tmpdir");
    var path = tmp.filePath("fresh.txt");

    var sf = new QSaveFile(path);
    t.ok(sf.open(QIODevice.WriteOnly), "open new file");
    sf.write(new Uint8Array([72, 105]).buffer);  // "Hi"
    t.ok(sf.commit(), "commit new file");

    var f = new QFile(path);
    t.ok(f.open(QIODevice.ReadOnly), "read back");
    t.equal(f.readAll().toString(), "Hi", "content correct");
    f.close();
    tmp.remove();
});

t.summary();
