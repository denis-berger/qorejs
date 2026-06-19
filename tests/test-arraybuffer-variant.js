#!/usr/bin/env qorejs
// Spike: verify ArrayBuffer <-> QVariant conversion works correctly.
// This exercises the exact path that JsSqlQuery::bindValue / value() will use:
//   JS ArrayBuffer  -->  QVariant(QByteArray)  [for bind inputs]
//   QVariant(QByteArray)  -->  JS ArrayBuffer  [for result values]
//
// QSettings is the test vehicle: setValue(key, QVariant) and value(key) -> QVariant
// go through the same V4 marshalling as any Q_INVOKABLE taking/returning QVariant.
var t = require("../lib/test");

var tmpPath = "/tmp/qorejs-ab-variant-test-" + Date.now() + ".ini";

t.run("QByteArray -> QVariant -> JS (output direction)", function () {
    // readAll() returns a QByteArray, V4 gives us an ArrayBuffer.
    var f = new QFile("/etc/hostname");
    f.open(QIODevice.ReadOnly);
    var buf = f.readAll();
    f.close();
    t.equal(buf.constructor.name, "ArrayBuffer", "readAll() is ArrayBuffer");
    t.ok(buf.toString().length > 0, "has content");
});

t.run("ArrayBuffer -> QVariant -> store -> load -> ArrayBuffer (round-trip)", function () {
    var f = new QFile("/etc/hostname");
    f.open(QIODevice.ReadOnly);
    var original = f.readAll();   // ArrayBuffer
    f.close();
    var originalStr = original.toString().trim();

    // Store: ArrayBuffer passed to setValue(key, QVariant) — V4 must convert
    // ArrayBuffer -> QVariant(QByteArray) here.
    var s = new QSettings(tmpPath, QSettings.IniFormat);
    s.setValue("blob", original);
    s.sync();

    // Load: value() returns QVariant — V4 must convert QVariant(QByteArray)
    // -> ArrayBuffer here.
    var s2 = new QSettings(tmpPath, QSettings.IniFormat);
    var back = s2.value("blob");

    t.equal(back.constructor.name, "ArrayBuffer", "loaded value is ArrayBuffer");
    t.equal(back.toString().trim(), originalStr, "content preserved through round-trip");
});

t.run("Uint8Array.buffer -> QVariant -> ArrayBuffer (binary round-trip)", function () {
    // Simulate a script constructing binary data manually (e.g. for a BLOB column).
    var payload = [0x00, 0x01, 0x02, 0xFF, 0xFE, 0x7F];
    var arr = new Uint8Array(payload);

    var s = new QSettings(tmpPath, QSettings.IniFormat);
    s.setValue("binblob", arr.buffer);
    s.sync();

    var s2 = new QSettings(tmpPath, QSettings.IniFormat);
    var back = s2.value("binblob");
    t.equal(back.constructor.name, "ArrayBuffer", "binary blob loaded as ArrayBuffer");

    var backArr = new Uint8Array(back);
    t.equal(backArr.length, payload.length, "length preserved");
    var match = true;
    for (var i = 0; i < payload.length; i++) {
        if (backArr[i] !== payload[i]) { match = false; break; }
    }
    t.ok(match, "byte values preserved (including 0x00 and 0xFF)");
});

t.run("null/undefined bind values -> QVariant()", function () {
    // SQL NULL should come from JS null or undefined.
    // QSettings stores null QVariant as absent key.
    var s = new QSettings(tmpPath, QSettings.IniFormat);
    s.setValue("nullkey", null);
    s.sync();
    // QSettings treats null QVariant as remove — key should be absent.
    var s2 = new QSettings(tmpPath, QSettings.IniFormat);
    // value() with a default lets us check: if key absent, default returned.
    var v = s2.value("nullkey", "MISSING");
    // Either the key is absent (returns "MISSING") or it stored null correctly.
    // Both are acceptable — we just want no crash.
    t.ok(v === "MISSING" || v === null || v === undefined,
         "null value survives without crash: got " + v);
});

t.run("scalar types: string/int/double -> QVariant -> back", function () {
    var s = new QSettings(tmpPath, QSettings.IniFormat);
    s.setValue("str", "hello world");
    s.setValue("int", 42);
    s.setValue("dbl", 3.14);
    s.sync();

    var s2 = new QSettings(tmpPath, QSettings.IniFormat);
    // QSettings returns strings for all scalars in IniFormat; the important
    // thing is no crash and the data is recoverable.
    var str = s2.value("str");
    var num = s2.value("int");
    var dbl = s2.value("dbl");
    t.ok(str !== null && str !== undefined, "string value present");
    t.ok(num !== null && num !== undefined, "int value present");
    t.ok(dbl !== null && dbl !== undefined, "double value present");
    // toString coercion should work regardless of how V4 typed the return
    t.ok(String(str).indexOf("hello") !== -1, "string content recoverable");
});

// Cleanup
var cleanup = new QFile(tmpPath);
if (cleanup.exists()) cleanup.remove();

t.summary();
