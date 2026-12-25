// A Worker runs on a thread of its own: while it computes, the main loop goes
// on. Until 2026-12 it ran nested in the main loop and froze it; every other
// Worker test passed all the same.
var ticks = 0;
setInterval(function () { ticks++; }, 20);

function check(ok, what) {
    if (!ok) { console.error("FAIL: " + what); exit(1); }
    return ok;
}

// No reference is kept: a running worker must survive the GC on its own.
(function () {
    var w = new Worker("fixtures/worker-busy.js");
    w.onmessage = function (args) {
        w.terminate();
        var here = new QFileInfo("/proc/thread-self").canonicalFilePath();
        if (!check(args[0] !== here, "worker ran on the main thread " + here)) return;
        // 600 ms of work is 30 ticks; 5 leaves room for a loaded machine.
        if (!check(ticks >= 5, "main loop stood still, " + ticks + " ticks")) return;
        console.log("worker thread: OK");
        exit(0);
    };
    w.postMessage(600);
})();
setTimeout(gc, 100);

setTimeout(function () { check(false, "no reply"); }, 8000);
