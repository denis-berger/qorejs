#!/usr/bin/env qorejs
var t = require("../lib/test");

// Encode a JS string to UTF-8 bytes as QByteArray (ArrayBuffer).
// QFile.readAll() etc. return ArrayBuffer; QCryptographicHash.addData() accepts it.
// For string-to-bytes, write to a QTemporaryFile then readAll back.
function strToBytes(str) {
    var tmp = new QTemporaryFile();
    tmp.open();
    var ts = new QTextStream(tmp);
    ts.write(str);
    ts.flush();
    tmp.seek(0);
    var bytes = tmp.readAll();
    tmp.close();
    tmp.remove();
    return bytes;
}

t.run("enum constants", function () {
    t.equal(typeof QCryptographicHash.Md5, "number", "Md5 enum");
    t.equal(typeof QCryptographicHash.Sha1, "number", "Sha1 enum");
    t.equal(typeof QCryptographicHash.Sha256, "number", "Sha256 enum");
    t.equal(typeof QCryptographicHash.Sha512, "number", "Sha512 enum");
    t.equal(typeof QCryptographicHash.Keccak_256, "number", "Keccak_256 enum");
    t.equal(typeof QCryptographicHash.Blake2s_256, "number", "Blake2s_256 enum");
});

t.run("incremental md5 known vector", function () {
    var h = new QCryptographicHash(QCryptographicHash.Md5);
    h.addData(strToBytes("hello"));
    var hex = h.resultHex();
    t.equal(hex, "5d41402abc4b2a76b9719d911017c592", "md5(hello)");
});

t.run("incremental sha256 known vector", function () {
    var h = new QCryptographicHash(QCryptographicHash.Sha256);
    h.addData(strToBytes("hello"));
    var hex = h.resultHex();
    t.equal(hex, "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824",
            "sha256(hello)");
});

t.run("result returns ArrayBuffer-like", function () {
    var h = new QCryptographicHash(QCryptographicHash.Sha256);
    h.addData(strToBytes("x"));
    var r = h.result();
    t.ok(r !== null && r !== undefined, "result non-null");
    // ArrayBuffer proxy: toString() gives the raw bytes, not hex
    t.ok(typeof r.toString === "function", "result has toString");
});

t.run("reset clears state", function () {
    var h = new QCryptographicHash(QCryptographicHash.Md5);
    h.addData(strToBytes("hello"));
    h.reset();
    h.addData(strToBytes("hello"));
    t.equal(h.resultHex(), "5d41402abc4b2a76b9719d911017c592", "same result after reset+add");
});

t.run("QCryptographicHash.hash shim", function () {
    t.equal(typeof QCryptographicHash.hash, "function", "hash shim exists");
    var r = QCryptographicHash.hash(strToBytes("hello"), QCryptographicHash.Md5);
    t.ok(r !== null && r !== undefined, "hash() returns value");
});

t.run("QCryptographicHash.hashHex shim", function () {
    t.equal(typeof QCryptographicHash.hashHex, "function", "hashHex shim exists");
    var hex = QCryptographicHash.hashHex(strToBytes("hello"), QCryptographicHash.Md5);
    t.equal(hex, "5d41402abc4b2a76b9719d911017c592", "hashHex(hello, Md5)");
});

t.summary();
