#!/usr/bin/env qorejs
// lib/ble-frames.js — the BLE link's chunk framing (plans/027-wui-local-home.md
// §8.3). No radio: encode / decode round trips, MTU sizing, loss detection,
// UTF-8 across chunk boundaries, the RX info handshake.
var t = require("../lib/test");
var F = require("../lib/ble-frames");

function roundTrip(text, payload) {
    var enc = new F.Encoder(), dec = new F.Decoder(), out = [];
    enc.encode(text, payload).forEach(function (c) {
        t.ok(c.length <= payload + 1, "chunk within payload + header");
        var r = dec.push(c);
        if (r !== null) out.push(r);
    });
    return out;
}

// First: a heap that others have grown would hide it.
t.run("chunks without payload take no memory", function () {
    function kib() {
        var f = new QFile("/proc/self/statm");
        f.open(QIODevice.ReadOnly);
        return +f.readAll().toString().split(" ")[1] * 4;
    }
    var dec = new F.Decoder(), chunk = new Uint8Array(1), before = kib();
    for (var i = 0; i < 100000; i++) { chunk[0] = i & 0x7f; dec.push(new Uint8Array(chunk)); }
    gc();
    t.ok(kib() - before < 8000, "grew by " + (kib() - before) + " KiB");
    var last = new Uint8Array([0x80 | i & 0x7f, 0x6f, 0x6b]);
    t.equal(dec.push(last), "ok");
});

t.run("single-chunk frame", function () {
    var c = new F.Encoder().encode('{"t":"hello"}', 100);
    t.equal(c.length, 1);
    t.equal(c[0][0], 0x80, "FIN, seq 0");
    t.deepEqual(roundTrip('{"t":"hello"}', 100), ['{"t":"hello"}']);
});

t.run("empty frame is one FIN chunk", function () {
    var c = new F.Encoder().encode("", 20);
    t.equal(c.length, 1);
    t.equal(c[0].length, 1);
    t.deepEqual(roundTrip("", 20), [""]);
});

t.run("multi-chunk frame, exact multiple and remainder", function () {
    var s40 = new Array(41).join("x"), s45 = s40 + "yyyyy";
    t.equal(new F.Encoder().encode(s40, 20).length, 2);
    t.equal(new F.Encoder().encode(s45, 20).length, 3);
    t.deepEqual(roundTrip(s45, 20), [s45]);
});

t.run("UTF-8 split across chunks", function () {
    var s = "Grüße — 温度 🌡️ ok";
    // payload 1 forces every multi-byte sequence across chunk boundaries
    t.deepEqual(roundTrip(s, 1), [s]);
    t.deepEqual(roundTrip(s, 3), [s]);
});

t.run("seq wraps at 128 across frames", function () {
    var enc = new F.Encoder(), dec = new F.Decoder(), got = 0;
    for (var i = 0; i < 300; i++) {
        enc.encode("frame " + i, 4).forEach(function (c) {
            var r = dec.push(c);
            if (r !== null) { t.equal(r, "frame " + got); got++; }
        });
    }
    t.equal(got, 300);
});

t.run("lost chunk throws", function () {
    var c = new F.Encoder().encode(new Array(61).join("z"), 20);
    var dec = new F.Decoder();
    dec.push(c[0]);
    t.throws(function () { dec.push(c[2]); });
});

t.run("empty chunk throws", function () {
    t.throws(function () { new F.Decoder().push(new Uint8Array(0)); });
});

t.run("oversized frame refused both ways", function () {
    var big = new Array(F.MAX_FRAME + 2).join("a");
    t.throws(function () { new F.Encoder().encode(big, 500); });
    var dec = new F.Decoder(), chunk = new Uint8Array(501), threw = false;
    try {
        for (var i = 0; i < 3000; i++) {
            chunk[0] = i & 0x7f;                 // never FIN
            dec.push(chunk);
        }
    } catch (e) { threw = /over/.test(e.message); }
    t.ok(threw, "decoder stops at MAX_FRAME");
});

t.run("a long frame, then a short one", function () {
    var enc = new F.Encoder(), dec = new F.Decoder(), long = new Array(20001).join("a\u00e9"), got = null;
    enc.encode(long, 100).forEach(function (c) { got = dec.push(c); });
    t.ok(got === long, "the long one, over several buffers");
    t.equal(dec.push(enc.encode("b", 100)[0]), "b");
});

t.run("decoder accepts ArrayBuffer and arrays", function () {
    var c = new F.Encoder().encode("ab", 10)[0];
    t.equal(new F.Decoder().push(c.buffer), "ab");
    t.equal(new F.Decoder().push(Array.prototype.slice.call(c)), "ab");
});

t.run("malformed UTF-8 decodes to U+FFFD", function () {
    t.equal(F.utf8Decode(new Uint8Array([0x61, 0xff, 0x62])), "a�b");
    t.equal(F.utf8Decode(new Uint8Array([0xe2, 0x82])), "��");
});

t.run("payloadMax", function () {
    t.equal(F.payloadMax(23), 19);
    t.equal(F.payloadMax(0), 19, "below the ATT minimum: 23");
    t.equal(F.payloadMax(517), 513, "notify: mtu - 3 - 1");
    t.equal(F.payloadMax(517, true), 511, "write: Chrome's 512 cap");
    t.equal(F.payloadMax(185, true), 181);
});

t.run("info handshake", function () {
    t.deepEqual(F.parseInfo(F.info(247)), { v: 1, mtu: 247 });
    t.throws(function () { F.parseInfo(F.utf8Encode('{"v":2,"mtu":23}')); });
});

t.summary();
