#!/usr/bin/env qorejs
// QElapsedTimer — monotonic stopwatch (time.monotonic / performance.now).
// Timing asserts are deliberately loose (>= 0, non-decreasing) to stay robust
// under load; we test the state machine, not wall-clock accuracy.
var t = require("../lib/test");

t.run("QElapsedTimer: validity lifecycle", function () {
    var et = new QElapsedTimer();
    t.equal(et.isValid(), false, "invalid before start");
    et.start();
    t.equal(et.isValid(), true, "valid after start");
    et.invalidate();
    t.equal(et.isValid(), false, "invalid after invalidate");
});

t.run("QElapsedTimer: elapsed is monotonic non-negative", function () {
    var et = new QElapsedTimer();
    et.start();
    var e1 = et.elapsed();
    t.ok(e1 >= 0, "elapsed() >= 0");
    t.ok(et.nsecsElapsed() >= 0, "nsecsElapsed() >= 0");
    // Busy-spin a touch so time advances.
    var x = 0;
    for (var i = 0; i < 2000000; i++) x += i;
    t.ok(et.elapsed() >= e1, "elapsed() non-decreasing");
    t.ok(et.hasExpired(0), "hasExpired(0) true once any time passed");
    t.equal(et.hasExpired(3600000), false, "hasExpired(1h) false");
});

t.run("QElapsedTimer: restart returns prior interval", function () {
    var et = new QElapsedTimer();
    et.start();
    var prev = et.restart();
    t.ok(prev >= 0, "restart() returns prior interval >= 0");
    t.equal(et.isValid(), true, "still valid after restart");
});

t.summary();
