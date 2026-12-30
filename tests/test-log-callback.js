#!/usr/bin/env qorejs
// Log.callbackBackend() and Log.inject() (plans/done/010-qml-logging.md §5.2): a record that is
// put in reaches a backend like any other.

function fail(msg) { console.error("FAIL:", msg); exit(1); }

var got = [];
var cb = Log.callbackBackend(function (rec) { got.push(rec); });
// Per-backend filter applies to a callback backend like any other: "noisy"
// records must never reach it.
cb.setFilter("noisy", "off");
Log.addBackend(cb);

// What a callback throws is a warning for the others, not for itself, also when all of them throw.
var calls = { a: [], b: [] };
["a", "b"].forEach(function (name) {
    var bad = Log.callbackBackend(function (rec) { calls[name].push(rec.msg); throw new Error("from " + name); });
    bad.setDefaultLevel("off");
    bad.setFilter("bad", "dbg");
    bad.setFilter("default", "wrn");
    Log.addBackend(bad);
});
Log.get("bad").inf("both throw");

Log.get("app").inf("hello");
Log.get("noisy").err("must not arrive");     // dropped by the backend's filter

// An injected record — as if received from another process. It skips
// QLoggingCategory (no local category named "dev.sensor" exists) but must still
// land in the ring, the backends and history().
Log.inject({ level: "wrn", category: "dev.sensor", msg: "link down",
             time: 1700000000000, file: "file:///dev.qml", line: 12 });
Log.inject({ category: "dev.sensor", msg: "no level, no time" });   // defaults

// The callback backend is DEFERRED: records reach it on the main thread one
// event-loop turn later, so assert from a timer, not inline.
setTimeout(function () {
    var by = {};
    got.forEach(function (r) { by[r.msg] = r; });

    if (!by["hello"]) fail("locally logged record never reached the callback");
    if (by["hello"].level !== "inf") fail("wrong level: " + by["hello"].level);
    if (by["must not arrive"]) fail("per-backend filter ignored by callback backend");

    var w = by["link down"];
    if (!w) fail("injected record never reached the callback");
    if (w.level !== "wrn") fail("injected level lost: " + w.level);
    if (w.category !== "dev.sensor") fail("injected category lost: " + w.category);
    if (w.time !== 1700000000000) fail("injected timestamp lost: " + w.time);
    if (w.line !== 12) fail("injected line lost: " + w.line);

    var d = by["no level, no time"];
    if (!d) fail("injected record with defaults never arrived");
    if (d.level !== "dbg") fail("absent level should default to dbg, got " + d.level);
    if (!(d.time > 0)) fail("absent time should be stamped now, got " + d.time);

    var threw = got.filter(function (r) { return /^Log\.callbackBackend\(\): Error: from /.test(r.msg); });
    if (threw.length !== 4 || threw.some(function (r) { return r.level !== "wrn"; }))
        fail("expected 4 warnings about callbacks that throw, got " + JSON.stringify(threw));
    ["a", "b"].forEach(function (name) {
        var own = calls[name].filter(function (m) { return m.indexOf("from " + name) >= 0; });
        if (calls[name].length !== 2 || own.length)
            fail("callback " + name + " got " + JSON.stringify(calls[name]));
    });

    // Injected records are indistinguishable downstream — history() has them too.
    var inHistory = Log.history().filter(function (r) {
        return r.category === "dev.sensor" && r.msg === "link down";
    });
    if (inHistory.length !== 1) fail("injected record missing from history()");

    // Log.removeBackend(), for a backend that belongs to a connection. It is deleted, so the variable
    // must not be used after that.
    Log.removeBackend(cb);
    var countAtRemoval = got.length;
    Log.get("app").inf("after removal");
    setTimeout(function () {
        if (got.length !== countAtRemoval)
            fail("removed backend still received " + (got.length - countAtRemoval) +
                 " record(s)");
        // The record itself still happened — removal unhooks one sink, it does
        // not suppress logging.
        var stillLogged = Log.history().filter(function (r) {
            return r.msg === "after removal";
        });
        if (stillLogged.length !== 1) fail("removeBackend suppressed the record itself");
        print("OK");
        exit(0);
    }, 50);
}, 50);
