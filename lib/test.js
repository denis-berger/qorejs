// lib/test.js — minimal test framework for dosjs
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
    if (!re.test(str)) {
        throw new Error((msg || "match") + " — string does not match " + re);
    }
}

function run(name, fn) {
    try {
        fn();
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
    throws: throws,
    match: match,
    run: run,
    summary: summary
};
