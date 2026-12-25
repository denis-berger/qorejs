// lib/bluez-common.js — what bluez-advertisement.js, bluez-gatt.js and
// bluez-agent.js share: byte values, error answers, delayed answers and the
// order of register() / unregister().

var dbus = require("qore:dbus");

// The UTF-8 bytes of a text; half a surrogate pair becomes U+FFFD.
function utf8(s) {
    var out = [];
    for (var i = 0; i < s.length; i++) {
        var c = s.charCodeAt(i);
        if (c >= 0xd800 && c < 0xe000) {
            var low = c < 0xdc00 ? s.charCodeAt(i + 1) : 0;    // NaN past the end
            if (low >= 0xdc00 && low < 0xe000) {
                c = 0x10000 + ((c - 0xd800) << 10) + (low - 0xdc00);
                i++;
            } else {
                c = 0xfffd;
            }
        }
        if (c < 0x80) out.push(c);
        else if (c < 0x800) out.push(0xc0 | c >> 6, 0x80 | c & 63);
        else if (c < 0x10000) out.push(0xe0 | c >> 12, 0x80 | c >> 6 & 63, 0x80 | c & 63);
        else out.push(0xf0 | c >> 18, 0x80 | c >> 12 & 63, 0x80 | c >> 6 & 63, 0x80 | c & 63);
    }
    return out;
}

// An ArrayBuffer from an ArrayBuffer, a typed array or an array of byte values;
// from a string as well with `text`. A TypeError names `what`.
function toBuffer(v, what, text) {
    if (v instanceof ArrayBuffer) return v;
    if (ArrayBuffer.isView(v)) return v.buffer.slice(v.byteOffset, v.byteOffset + v.byteLength);
    if (text && typeof v === "string") return new Uint8Array(utf8(v)).buffer;
    if (!Array.isArray(v))
        throw new TypeError(what + ": expected an ArrayBuffer, a typed array" +
                            (text ? ", a string" : "") + " or an array of byte values");
    v.forEach(function (b, i) {
        if (typeof b !== "number" || b !== Math.floor(b) || b < 0 || b > 255)
            throw new TypeError(what + "[" + i + "]: " + b + " is not a byte value (0..255)");
    });
    return new Uint8Array(v).buffer;
}

// What a handler returns, throws or rejects with to answer org.bluez.Error.<Name>.
function error(name, message) {
    return { __dbusError: "org.bluez.Error." + name, message: message || name };
}

function isError(r) { return r !== null && typeof r === "object" && !!r.__dbusError; }

// Answer an `async: true` D-Bus call: run() is the handler, finish(value) turns
// its result into the reply value (or an error object). A throw or rejection
// carrying error(...) answers that error, any other one org.bluez.Error.<other>
// with its text. Caught on every path: throws inside .then are swallowed
// (quirk #17).
function settle(run, reply, finish, other) {
    function fail(e) {
        if (isError(e)) reply.resolve(e);
        else reply.reject("org.bluez.Error." + other, String(e && e.message || e));
    }
    function done(v) {
        try { reply.resolve(finish(v)); } catch (e) { fail(e); }
    }
    var r;
    try { r = run(); } catch (e) { fail(e); return; }
    if (r && typeof r.then === "function") r.then(done, fail);
    else done(r);
}

// Promise of one call to a BlueZ manager. It rejects with an Error whose
// `dbusError` is the D-Bus name ("org.bluez.Error.AlreadyExists").
function managerCall(path, iface, method, args, sig) {
    var mgr = new dbus.QDBusInterface("org.bluez", path, iface, "system");
    return new Promise(function (resolve, reject) {
        // Async on purpose: BlueZ reads our objects back while it handles the
        // call, which a blocking one would deadlock.
        mgr.callAsync(method, args, function (reply, err, name) {
            if (!err) { resolve(); return; }
            var e = new Error(method + ": " + err);
            e.dbusError = name;
            reject(e);
        }, sig);
    });
}

// Runs steps one at a time, each a function that may return a Promise: a
// register() while an unregister() is under way waits for it, and the other way
// round. A step with nothing before it runs at once.
function Queue() { this._last = null; }

Queue.prototype.run = function (step) {
    var self = this, mine;
    if (this._last) {
        mine = this._last.then(step, step);
    } else {
        try { mine = Promise.resolve(step()); } catch (e) { mine = Promise.reject(e); }
    }
    function over() { if (self._last === mine) self._last = null; }
    this._last = mine;
    mine.then(over, over);
    return mine;
};

module.exports = { toBuffer: toBuffer, utf8: utf8, error: error, isError: isError, settle: settle,
                   managerCall: managerCall, Queue: Queue };
