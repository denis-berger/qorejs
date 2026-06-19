#!/usr/bin/env qorejs
var t = require("../lib/test");

t.run("type check", function () {
    t.equal(typeof QTextStream, "function", "QTextStream is constructible");
    t.equal(typeof QTextStream.Ok, "number", "Ok enum");
    t.equal(typeof QTextStream.ReadPastEnd, "number", "ReadPastEnd enum");
    t.equal(typeof QTextStream.WriteFailed, "number", "WriteFailed enum");
    t.equal(typeof QTextStream.Utf8, "number", "Utf8 encoding enum");
});

t.run("write to QFile then read back via QTextStream", function () {
    var tmp = new QTemporaryFile();
    t.ok(tmp.open(), "tmp open");

    var ts = new QTextStream(tmp);
    t.ok(ts.isValid(), "stream valid with QFile device");
    ts.write("line one\n");
    ts.write("line two\n");
    ts.flush();
    tmp.seek(0);

    var ts2 = new QTextStream(tmp);
    var l1 = ts2.readLine();
    var l2 = ts2.readLine();
    t.equal(l1, "line one", "readLine 1");
    t.equal(l2, "line two", "readLine 2");
    t.ok(ts2.atEnd(), "atEnd after two lines");

    tmp.close();
    tmp.remove();
});

t.run("readAll", function () {
    var tmp = new QTemporaryFile();
    t.ok(tmp.open(), "tmp open");

    // Write "hello\nworld\n" as ASCII bytes (no TextEncoder needed)
    var hello = new Uint8Array([104,101,108,108,111,10,119,111,114,108,100,10]);
    tmp.write(hello.buffer);
    tmp.seek(0);

    var ts = new QTextStream(tmp);
    var all = ts.readAll();
    t.ok(typeof all === "string", "readAll returns string");
    t.ok(all.indexOf("hello") >= 0, "readAll contains written text");
    tmp.close();
    tmp.remove();
});

t.run("status", function () {
    var tmp = new QTemporaryFile();
    t.ok(tmp.open(), "tmp open");
    var ts = new QTextStream(tmp);
    t.equal(ts.status(), QTextStream.Ok, "initial status Ok");
    tmp.close();
    tmp.remove();
});

t.run("pos and seek", function () {
    var tmp = new QTemporaryFile();
    t.ok(tmp.open(), "tmp open");

    var ts = new QTextStream(tmp);
    ts.write("abcde");
    ts.flush();
    ts.seek(0);
    t.equal(ts.pos(), 0, "pos after seek(0)");
    ts.readLine();
    t.ok(ts.pos() > 0, "pos advanced after read");

    tmp.close();
    tmp.remove();
});

t.summary();
