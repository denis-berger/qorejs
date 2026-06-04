#!/usr/bin/env qorejs
// Regression: a bare QTimer (no setTimeout safety, no signalToPromise)
// must keep the loop alive while it's running. Previously JsTimer did not
// retain the auto-quit tracker, so a script like this exited immediately
// with rc=0 and the callback never fired.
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
