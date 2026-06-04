#!/usr/bin/env qorejs
// Periodic timer using the QTimer object API (vs setTimeout/setInterval globals).
// Showcases: QTimer as a first-class object — start, stop, interval,
//            singleShot, timeout signal, signalToPromise.
//
//   qorejs examples/timer-objects.js

// Repeating timer — count 5 ticks then stop
var ticks = 0;
var ticker = new QTimer();
ticker.interval = 100;
ticker.timeout.connect(function () {
    ticks++;
    console.log("tick", ticks);
    if (ticks >= 5) {
        ticker.stop();
        console.log("ticker done");
    }
});
ticker.start();

// Single-shot timer via QTimer (not setTimeout)
var once = new QTimer();
once.setSingleShot(true);
once.interval = 300;
once.timeout.connect(function () {
    console.log("one-shot fired after", once.interval, "ms");
});
once.start();

// Promise-based wait for a single-shot timer
var p = new QTimer();
p.setSingleShot(true);
p.start(600);
signalToPromise(p, "timeout").then(function () {
    console.log("promise timer resolved");
    exit(0);
});

// Safety
setTimeout(function () { console.error("FAIL: hung"); exit(1); }, 3000);
