#!/usr/bin/env qorejs
// QDataStream — typed endian-aware binary pack/unpack (Python struct, Node Buffer).
// QtCore only.
var t = require("../lib/test");

function arr(ab) { return Array.from(new Uint8Array(ab)); }

t.run("QDataStream: BE int round-trips (default order)", function () {
    var s = new QDataStream();
    s.writeInt8(-1);
    s.writeUInt8(255);
    s.writeInt16(0x1234);
    s.writeUInt16(0xABCD);
    s.writeInt32(0x12345678);
    var buf = s.bytes();
    t.deepEqual(arr(buf), [255, 255, 18, 52, 171, 205, 18, 52, 86, 120], "BE wire bytes");

    var r = new QDataStream(buf);
    t.equal(r.readInt8(), -1, "int8");
    t.equal(r.readUInt8(), 255, "uint8");
    t.equal(r.readInt16(), 0x1234, "int16");
    t.equal(r.readUInt16(), 0xABCD, "uint16");
    t.equal(r.readInt32(), 0x12345678, "int32");
});

t.run("QDataStream: byte order swap verified on the wire", function () {
    var s = new QDataStream();
    s.setByteOrder(QDataStream.LittleEndian);
    s.writeInt32(0x12345678);
    var buf = s.bytes();
    // LE on the wire = 78 56 34 12.
    t.deepEqual(arr(buf), [0x78, 0x56, 0x34, 0x12], "LE wire bytes reversed");

    // Same bytes read as default big-endian give the swapped value.
    var be = new QDataStream(buf);
    t.equal(be.readInt32(), 0x78563412, "LE bytes read as BE = swapped");

    // And LE read-back round-trips.
    var le = new QDataStream(buf);
    le.setByteOrder(QDataStream.LittleEndian);
    t.equal(le.readInt32(), 0x12345678, "LE round-trip");
    t.equal(QDataStream.LittleEndian, 1, "LittleEndian enum value");
    t.equal(QDataStream.BigEndian, 0, "BigEndian enum value");
});

t.run("QDataStream: 64-bit + unsigned widths stay non-negative", function () {
    var s = new QDataStream();
    s.writeUInt32(0xFFFFFFFF);   // > int32 max
    s.writeUInt64(0x100000000);  // 2^32, > uint32 max, exact in double
    s.writeInt64(-5);
    var buf = s.bytes();

    var r = new QDataStream(buf);
    t.equal(r.readUInt32(), 4294967295, "uint32 not sign-extended to -1");
    t.equal(r.readUInt64(), 4294967296, "uint64 holds 2^32");
    t.equal(r.readInt64(), -5, "int64 negative");
});

t.run("QDataStream: float + double", function () {
    var s = new QDataStream();
    s.writeFloat(1.5);     // exact in float
    s.writeDouble(3.141592653589793);
    var buf = s.bytes();

    var r = new QDataStream(buf);
    t.equal(r.readFloat(), 1.5, "float exact");
    t.equal(r.readDouble(), 3.141592653589793, "double round-trip");
});

t.run("QDataStream: raw bytes round-trip", function () {
    var s = new QDataStream();
    var payload = new Uint8Array([1, 2, 3, 4, 5]);
    var n = s.writeBytes(payload.buffer);
    t.equal(n, 5, "writeBytes returns count");
    var r = new QDataStream(s.bytes());
    t.deepEqual(arr(r.readBytes(3)), [1, 2, 3], "readBytes(3)");
    t.equal(r.skip(1), 1, "skip 1");
    t.deepEqual(arr(r.readBytes(1)), [5], "readBytes(1) after skip");
});

t.run("QDataStream: read past end flips status", function () {
    var r = new QDataStream(new Uint8Array([1, 2, 3, 4]).buffer);
    t.equal(r.status(), QDataStream.Ok, "status Ok initially");
    t.equal(r.readInt32(), 0x01020304, "first int32 ok");
    t.equal(r.atEnd(), true, "atEnd after consuming");
    var past = r.readInt32();          // nothing left
    t.equal(past, 0, "past-end read yields 0");
    t.equal(r.status(), QDataStream.ReadPastEnd, "status ReadPastEnd");
    r.resetStatus();
    t.equal(r.status(), QDataStream.Ok, "resetStatus clears");
});

t.run("QDataStream: pos / size / reset", function () {
    var s = new QDataStream();
    s.writeInt32(1);
    s.writeInt32(2);
    t.equal(s.size(), 8, "size after two int32");
    t.equal(s.pos(), 8, "pos at end");

    var r = new QDataStream(s.bytes());
    r.readInt32();
    t.equal(r.pos(), 4, "pos advances");
    r.reset();
    t.equal(r.pos(), 0, "reset seeks to 0");
    t.equal(r.readInt32(), 1, "re-read after reset");
});

t.summary();
