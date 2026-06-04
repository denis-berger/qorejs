#!/usr/bin/env qorejs
// Compute SHA-256 of a file passed as argv[0]. Streams through
// QCryptographicHash.addData in chunks for memory efficiency.
//
// Usage: qorejs examples/hash-file.js <path>

if (argv.length < 2) {
    console.error("Usage: hash-file.js <path>");
    exit(1);
}

var path = argv[1];
var f = new QFile(path);
if (!f.open(QIODevice.ReadOnly)) {
    console.error("Cannot open:", path, f.errorString());
    exit(1);
}

var h = new QCryptographicHash(QCryptographicHash.Sha256);
var CHUNK = 65536;
do {
    var chunk = f.read(CHUNK);
    if (chunk.byteLength === 0) break;
    h.addData(chunk);
} while (chunk.byteLength === CHUNK);
f.close();

console.log(h.resultHex() + "  " + path);
exit(0);
