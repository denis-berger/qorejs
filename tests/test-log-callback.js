#!/usr/bin/env qorejs
// Log.callbackBackend() + Log.inject() — the two halves of the script-facing
// backend seam (plans/done/010-qml-logging.md §5.2, used by the tui-remote log channel,
// plans/009-tui-remote.md §6.4). No network: a callback backend collects records
// in-process, and injected records are asserted to reach it exactly like
// locally-logged ones.

function fail(msg) { console.error("FAIL:", msg); exit(1); }

var got = [];
var cb = Log.callbackBackend(function (rec) { got.push(rec); });
// Per-backend filter applies to a callback backend like any other: "noisy"
// records must never reach it.
cb.setFilter("noisy", "off");
Log.addBackend(cb);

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

    // Injected records are indistinguishable downstream — history() has them too.
    var inHistory = Log.history().filter(function (r) {
        return r.category === "dev.sensor" && r.msg === "link down";
    });
    if (inHistory.length !== 1) fail("injected record missing from history()");

    // Log.removeBackend: the undo for a backend whose owner is TRANSIENT (a
    // per-connection subscription on a server — tui-remote §6.4 gives every
    // peer its own). addBackend took ownership, so this is the only way to
    // give it back; the JS handle is dangling afterwards and must not be
    // touched again.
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
