#!/usr/bin/env qorejs
// QTimer, as an object that can be started, stopped and changed; setTimeout() has none of that.
//
//   qorejs examples/timer-objects.js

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

var once = new QTimer();
once.setSingleShot(true);
once.interval = 300;
once.timeout.connect(function () {
    console.log("one-shot fired after", once.interval, "ms");
});
once.start();

var p = new QTimer();
p.setSingleShot(true);
p.start(600);
signalToPromise(p, "timeout").then(function () {
    console.log("promise timer resolved");
    exit(0);
});

setTimeout(function () { console.error("FAIL: hung"); exit(1); }, 3000);
