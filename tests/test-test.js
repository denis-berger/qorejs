#!/usr/bin/env qorejs
// lib/test.js itself: what deepEqual takes for equal, and a test that would pass without
// having tested anything (review finding R13-9).
var t = require("../lib/test");

function same(a, b) {
    try { t.deepEqual(a, b); return true; } catch (e) { return false; }
}
function bytes() { return new Uint8Array(Array.from(arguments)); }

t.run("deepEqual: equal", function () {
    [
        [{ a: [1, { b: null }] }, { a: [1, { b: null }] }],
        [{ a: 1, b: 2 }, { b: 2, a: 1 }],
        [NaN, NaN], [undefined, undefined], [[], []],
        [new Date(5), new Date(5)], [bytes(1, 2).buffer, bytes(1, 2).buffer], [bytes(1, 2), bytes(1, 2)],
        [new Map([["a", [1]]]), new Map([["a", [1]]])], [new Set([1]), new Set([1])], [/a/i, /a/i],
        [new QFileInfo("/").absoluteFilePath(), "/"]
    ].forEach(function (p, i) { t.ok(same(p[0], p[1]), "pair " + i + ": " + JSON.stringify(p)); });
    // A QStringList is no Array, but looks like one.
    var list = new QDir("/proc/self/task/" + Sys.pid).entryList(["stat", "comm"]);
    t.ok(!Array.isArray(list), "a list of Qt");
    t.ok(same(list, ["comm", "stat"]) && same(["comm", "stat"], list), "a list of Qt and an array");
});

t.run("deepEqual: not equal", function () {
    [
        [{ a: undefined }, { b: 1 }], [{ a: undefined }, {}], [{ a: 1 }, { a: "1" }], [null, {}], [undefined, null],
        [[1, 2], [2, 1]], [[1], [1, 2]], [[], {}], [[], { length: 0 }], ["a", ["a"]],
        [new Date(0), new Date(5)], [new Date(0), {}], [bytes(1).buffer, bytes(2).buffer], [bytes(1), bytes(2)],
        [new Map([[1, 2]]), new Map()], [new Set([1]), new Set([2])], [/a/, /b/], [new Error("a"), new Error("b")]
    ].forEach(function (p, i) {
        t.ok(!same(p[0], p[1]), "pair " + i + ": " + JSON.stringify(p));
        t.ok(!same(p[1], p[0]), "pair " + i + " the other way round");
    });
});

t.run("match takes no missing text", function () {
    [undefined, null].forEach(function (v) { t.throws(function () { t.match(v, /undefined|null/); }, String(v)); });
    t.match("text", /ex/);
});

// A promise is no result: what fails in it later nobody sees. Needs a process of its own.
var p = new QProcess(), path = "/tmp/qorejs-test-test-" + Sys.pid + ".js", f = new QFile(path);
f.open(QIODevice.WriteOnly);
f.write('var t = require("' + __dirname + '/../lib/test"); t.run("later", function () { return Promise.resolve(); }); t.summary();');
f.close();
signalToPromise(p, "finished").then(function (args) {
    var code = args[0];
    f.remove();
    t.run("run() with a promise fails", function () {
        t.equal(code, 1, "exit code");
        t.match(p.readAllStandardError().toString(), /returns a promise/);
    });
    t.summary();
}).catch(function (e) { console.error("FAIL:", e); exit(1); });
p.start(new QFileInfo("/proc/self/exe").canonicalFilePath(), [path]);
