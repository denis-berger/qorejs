// lib/ble-frames.js — text frames over a BLE GATT link (docs/tui/15-device-state.md, "Wire
// format"). qorejs loads it with require(), the wasm page with a <script> tag
// (window.QoreBleFrames). No TextEncoder: V4 has none.
//
// A frame is a UTF-8 text in one or more chunks, each one a write or a notification:
//   byte 0      bit 7: the last chunk of the frame; bits 0-6: a number, from 0 for every link
//               and direction
//   byte 1..    payload
// The link layer loses nothing and keeps the order, so a gap means that a queue was full: the
// decoder throws, and the link has to be closed. The same for a frame over MAX_FRAME.
//
//   var F = require("../lib/ble-frames");
//   var enc = new F.Encoder(), dec = new F.Decoder();
//   enc.encode(text, F.payloadMax(mtu)).forEach(write);   // Uint8Array chunks
//   var text = dec.push(chunk);                // a whole frame, or null
//
// First the central reads RX, and the device answers info(mtu): a browser never learns the MTU.
(function (root, factory) {
    var m = factory();
    if (typeof module !== "undefined" && module.exports) module.exports = m;
    else root.QoreBleFrames = m;
})(this, function () {

    var VERSION = 1;
    var MAX_FRAME = 1 << 20;
    // Chrome refuses a write over 512 bytes, whatever the MTU.
    var MAX_WRITE = 512;

    // Fixed forever: pages name them to find the device.
    var UUID = {
        service: "5f8a0001-2c4e-4d7b-9a61-3e0c7b1d9f42",
        rx: "5f8a0002-2c4e-4d7b-9a61-3e0c7b1d9f42",     // write: central -> device
        tx: "5f8a0003-2c4e-4d7b-9a61-3e0c7b1d9f42"      // notify: device -> central
    };

    function utf8Encode(s) {
        var out = [];
        for (var i = 0; i < s.length; i++) {
            var c = s.charCodeAt(i);
            if (c >= 0xd800 && c < 0xdc00 && i + 1 < s.length) {
                var d = s.charCodeAt(i + 1);
                if (d >= 0xdc00 && d < 0xe000) {
                    c = 0x10000 + ((c - 0xd800) << 10) + (d - 0xdc00);
                    i++;
                }
            }
            if (c >= 0xd800 && c < 0xe000) c = 0xfffd;     // lone surrogate
            if (c < 0x80) out.push(c);
            else if (c < 0x800) out.push(0xc0 | c >> 6, 0x80 | c & 63);
            else if (c < 0x10000) out.push(0xe0 | c >> 12, 0x80 | c >> 6 & 63, 0x80 | c & 63);
            else out.push(0xf0 | c >> 18, 0x80 | c >> 12 & 63, 0x80 | c >> 6 & 63, 0x80 | c & 63);
        }
        return new Uint8Array(out);
    }

    // The bytes come off a radio: what is malformed becomes U+FFFD, nothing throws.
    function utf8Decode(b) {
        var s = "", i = 0, n = b.length;
        function cont(k) { return k < n && (b[k] & 0xc0) === 0x80; }
        while (i < n) {
            var c = b[i], cp = 0xfffd, len = 1;
            if (c < 0x80) cp = c;
            else if (c >= 0xc2 && c < 0xe0 && cont(i + 1)) {
                cp = (c & 31) << 6 | b[i + 1] & 63; len = 2;
            } else if (c >= 0xe0 && c < 0xf0 && cont(i + 1) && cont(i + 2)) {
                cp = (c & 15) << 12 | (b[i + 1] & 63) << 6 | b[i + 2] & 63; len = 3;
                if (cp < 0x800 || (cp >= 0xd800 && cp < 0xe000)) cp = 0xfffd;
            } else if (c >= 0xf0 && c < 0xf5 && cont(i + 1) && cont(i + 2) && cont(i + 3)) {
                cp = (c & 7) << 18 | (b[i + 1] & 63) << 12 | (b[i + 2] & 63) << 6 | b[i + 3] & 63;
                len = 4;
                if (cp < 0x10000 || cp > 0x10ffff) cp = 0xfffd;
            }
            if (cp >= 0x10000) {
                cp -= 0x10000;
                s += String.fromCharCode(0xd800 + (cp >> 10), 0xdc00 + (cp & 1023));
            } else {
                s += String.fromCharCode(cp);
            }
            i += len;
        }
        return s;
    }

    function bytesOf(v) {
        if (v instanceof Uint8Array) return v;
        if (v instanceof ArrayBuffer) return new Uint8Array(v);
        if (v && v.buffer instanceof ArrayBuffer)              // DataView, other views
            return new Uint8Array(v.buffer, v.byteOffset, v.byteLength);
        if (Array.isArray(v)) return new Uint8Array(v);
        throw new TypeError("ble-frames: expected bytes");
    }

    // 3 bytes are the ATT header's, 1 is ours. `write`: by a central, for which Chrome's limit
    // counts too.
    function payloadMax(mtu, write) {
        var att = Math.max(23, mtu | 0) - 3;
        if (write) att = Math.min(att, MAX_WRITE);
        return att - 1;
    }

    function Encoder() { this.seq = 0; }

    Encoder.prototype.encode = function (text, payload) {
        if (!(payload > 0)) throw new RangeError("ble-frames: payload size must be > 0");
        var bytes = utf8Encode(String(text));
        if (bytes.length > MAX_FRAME) throw new RangeError("ble-frames: frame over " + MAX_FRAME + " bytes");
        var chunks = [], off = 0;
        do {
            var n = Math.min(payload, bytes.length - off);
            var c = new Uint8Array(n + 1);
            var fin = off + n === bytes.length;
            c[0] = (fin ? 0x80 : 0) | this.seq;
            this.seq = (this.seq + 1) & 0x7f;
            c.set(bytes.subarray(off, off + n), 1);
            chunks.push(c);
            off += n;
        } while (off < bytes.length);
        return chunks;
    };

    // The buffer doubles: a peer nobody has identified yet decides how many chunks come.
    function Decoder() { this.seq = 0; this._buf = new Uint8Array(256); this._size = 0; }

    // The text when `chunk` was the last one of a frame, else null. After a throw the decoder
    // cannot be used any more.
    Decoder.prototype.push = function (chunk) {
        var b = bytesOf(chunk);
        if (!b.length) throw new Error("ble-frames: empty chunk");
        var seq = b[0] & 0x7f;
        if (seq !== this.seq)
            throw new Error("ble-frames: chunk " + seq + " where " + this.seq + " was due (lost chunk)");
        this.seq = (this.seq + 1) & 0x7f;
        var size = this._size + b.length - 1;
        if (size > MAX_FRAME) throw new Error("ble-frames: frame over " + MAX_FRAME + " bytes");
        if (size > this._buf.length) {
            var bigger = new Uint8Array(Math.max(size, 2 * this._buf.length));
            bigger.set(this._buf.subarray(0, this._size));
            this._buf = bigger;
        }
        this._buf.set(b.subarray(1), this._size);
        this._size = size;
        if (!(b[0] & 0x80)) return null;
        this._size = 0;
        return utf8Decode(this._buf.subarray(0, size));
    };

    // `extra`: more fields ({phy: "2M"}); a reader ignores those it does not know.
    function info(mtu, extra) {
        var o = { v: VERSION, mtu: mtu | 0 };
        if (extra) Object.keys(extra).forEach(function (k) { if (extra[k]) o[k] = extra[k]; });
        return utf8Encode(JSON.stringify(o));
    }

    // {v, mtu[, phy]}. Throws for another version.
    function parseInfo(bytes) {
        var o = JSON.parse(utf8Decode(bytesOf(bytes)));
        if (!o || o.v !== VERSION) throw new Error("ble-frames: device speaks v" + (o && o.v) + ", not v" + VERSION);
        return o;
    }

    return {
        VERSION: VERSION, MAX_FRAME: MAX_FRAME, MAX_WRITE: MAX_WRITE, UUID: UUID,
        Encoder: Encoder, Decoder: Decoder, payloadMax: payloadMax,
        info: info, parseInfo: parseInfo,
        utf8Encode: utf8Encode, utf8Decode: utf8Decode
    };
});
