// lib/test.js — minimal test framework for qorejs
// Usage: var t = require("../lib/test");

var passed = 0;
var failed = 0;
var errors = [];

function ok(cond, msg) {
    if (!cond) throw new Error(msg || "assertion failed");
}

function equal(actual, expected, msg) {
    if (actual !== expected) {
        throw new Error((msg || "equal") + " — got: " + JSON.stringify(actual) + ", want: " + JSON.stringify(expected));
    }
}

function notEqual(actual, expected, msg) {
    if (actual === expected) {
        throw new Error((msg || "notEqual") + " — values are the same: " + JSON.stringify(actual));
    }
}

function throws(fn, msg) {
    var threw = false;
    try { fn(); } catch (e) { threw = true; }
    if (!threw) throw new Error(msg || "expected function to throw");
}

function match(str, re, msg) {
    if (str === undefined || str === null || !re.test(str)) {
        throw new Error((msg || "match") + " — does not match " + re + ": " + JSON.stringify(str));
    }
}

// Equal in value and in kind: two dates, buffers, maps by what is in them, NaN as NaN, a
// list of Qt (a QStringList) as the array it looks like.
function _deepEq(a, b) {
    if (a === b || (a !== a && b !== b)) return true;
    if (a === null || b === null || typeof a !== "object" || typeof b !== "object") return false;
    if (a instanceof Array || b instanceof Array) {
        if (!(a instanceof Array && b instanceof Array) || a.length !== b.length) return false;
        for (var i = 0; i < a.length; i++) if (!_deepEq(a[i], b[i])) return false;
        return true;
    }
    var kind = Object.prototype.toString.call(a);
    if (kind !== Object.prototype.toString.call(b)) return false;
    if (kind === "[object ArrayBuffer]") return _deepEq(Array.from(new Uint8Array(a)), Array.from(new Uint8Array(b)));
    if (kind === "[object Map]" || kind === "[object Set]" || ArrayBuffer.isView(a))
        return kind === "[object DataView]" ? _deepEq(a.buffer, b.buffer) : _deepEq(Array.from(a), Array.from(b));
    if (kind === "[object Date]") return _deepEq(a.getTime(), b.getTime());
    if (kind === "[object RegExp]" || kind === "[object Error]") return String(a) === String(b);
    var ak = Object.keys(a);
    if (ak.length !== Object.keys(b).length) return false;
    for (var j = 0; j < ak.length; j++)
        if (!Object.prototype.hasOwnProperty.call(b, ak[j]) || !_deepEq(a[ak[j]], b[ak[j]])) return false;
    return true;
}

function deepEqual(actual, expected, msg) {
    if (!_deepEq(actual, expected)) {
        throw new Error((msg || "deepEqual") +
            " — got: " + JSON.stringify(actual) +
            ", want: " + JSON.stringify(expected));
    }
}

function run(name, fn) {
    try {
        var result = fn();
        if (result && typeof result.then === "function")
            throw new Error("returns a promise: run() does not wait for one");
        passed++;
        console.log("  PASS:", name);
    } catch (e) {
        failed++;
        errors.push({ name: name, error: e.message || String(e) });
        console.error("  FAIL:", name, "—", e.message || e);
    }
}

function summary() {
    console.log("---");
    console.log("PASS " + passed + ", FAIL " + failed + ", TOTAL " + (passed + failed));
    if (errors.length > 0) {
        console.error("Failures:");
        for (var i = 0; i < errors.length; i++) {
            console.error("  - " + errors[i].name + ": " + errors[i].error);
        }
    }
    exit(failed > 0 ? 1 : 0);
}

module.exports = {
    ok: ok,
    equal: equal,
    notEqual: notEqual,
    deepEqual: deepEqual,
    throws: throws,
    match: match,
    run: run,
    summary: summary
};
