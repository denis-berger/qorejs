// tests/test_complete.js — Repl::complete (the Tab-completion core)
// `repl` is a global in script mode (lib/qore-runtime/runtime-setup.cpp), so the
// completion core is unit-testable directly, independent of the Tui/pty
// front-end. complete() returns { start, prefix, common, candidates }.

var t = require("../lib/test");

function has(arr, v) { return arr.indexOf(v) >= 0; }

t.run("global: prefix resolves to a candidate", function () {
    var c = repl.complete("cons", 4);
    t.ok(has(c.candidates, "console"), "console completes 'cons'");
    t.equal(c.prefix, "cons");
    t.equal(c.start, 0);
});

t.run("global: runtime globals are completable", function () {
    t.ok(has(repl.complete("req", 3).candidates, "require"), "require");
    t.ok(has(repl.complete("QFi", 3).candidates, "QFile"), "QFile");
});

t.run("start/prefix respect leading context", function () {
    var c = repl.complete("foo QFi", 7);   // space before the token
    t.equal(c.start, 4);
    t.equal(c.prefix, "QFi");
    t.ok(has(c.candidates, "QFile"));
});

t.run("member: dotted base enumerates its members", function () {
    var c = repl.complete("JSON.pa", 7);
    t.equal(c.candidates.length, 1, "JSON has one member matching 'pa'");
    t.equal(c.candidates[0], "parse");
    t.equal(c.common, "parse");   // single candidate => common is the whole name
    t.equal(c.prefix, "pa");
    t.equal(c.start, 5);
});

t.run("member: empty prefix lists all members", function () {
    var c = repl.complete("JSON.", 5);
    t.ok(has(c.candidates, "parse"));
    t.ok(has(c.candidates, "stringify"));
    t.ok(c.candidates.length >= 2);
});

t.run("common prefix extends beyond what was typed", function () {
    JSON.__cmpA = 1; JSON.__cmpB = 2;   // two members sharing "__cmp"
    var c = repl.complete("JSON.__cm", 9);   // prefix "__cm" -> common "__cmp"
    t.ok(has(c.candidates, "__cmpA"));
    t.ok(has(c.candidates, "__cmpB"));
    t.equal(c.common, "__cmp");
    t.ok(c.common.length > c.prefix.length, "common extends the typed prefix");
    delete JSON.__cmpA; delete JSON.__cmpB;
});

t.run("no candidates for an unknown prefix", function () {
    t.equal(repl.complete("zzqqxx", 6).candidates.length, 0);
});

t.run("bare Tab (empty global prefix) is suppressed", function () {
    t.equal(repl.complete("", 0).candidates.length, 0, "no flood of all globals");
});

t.run("scoped bail: a bracketed base yields no candidates", function () {
    // 'a[0].b' wants member completion of an expression — we don't evaluate
    // arbitrary expressions, so no candidates (and no wrong global fallback).
    t.equal(repl.complete("a[0].b", 5).candidates.length, 0);
});

t.run("cursor out of range is clamped", function () {
    var c = repl.complete("cons", 999);   // clamp to end (4)
    t.equal(c.prefix, "cons");
    t.ok(has(c.candidates, "console"));
});

t.summary();
