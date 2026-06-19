#!/usr/bin/env qorejs
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

// Constructor
var t = new QTimer();
assert(!t.isActive(), "not active initially");
assert(t.interval === 0, "interval default 0");
assert(!t.isSingleShot(), "not singleShot by default");

// setInterval + start
t.interval = 50;
assert(t.interval === 50, "interval set");
t.start();
assert(t.isActive(), "active after start");
assert(t.timerId() > 0, "has timer id");

// timeout signal fires
var count = 0;
t.timeout.connect(function () {
    count++;
    if (count >= 3) {
        t.stop();
        assert(!t.isActive(), "stopped");
        assert(count === 3, "fired 3 times");
        console.log("PASS: qtimer");
        exit(0);
    }
});

// singleShot mode
var t2 = new QTimer();
t2.setSingleShot(true);
assert(t2.isSingleShot(), "singleShot set");

// Safety: if something breaks, don't hang
setTimeout(function () {
    console.error("FAIL: timeout");
    exit(1);
}, 2000);
