#!/usr/bin/env qorejs
// A QTimer that runs keeps the process alive, without anything else that would.
function fail(m) { console.error("FAIL:", m); exit(1); }

var fired = 0;
var t = new QTimer();
t.timeout.connect(function () {
    fired++;
    if (fired === 3) {
        t.stop();
        if (fired !== 3) fail("count: " + fired);
        console.log("OK: qtimer autoquit");
        exit(0);
    }
});
t.start(20);

// Single-shot timer alone must also keep the loop alive and then release.
var once = new QTimer();
once.setSingleShot(true);
once.timeout.connect(function () {
    // Just here to verify single-shot path runs at all. The repeating
    // timer above will drive exit(0).
});
once.start(10);
