// Worker whose script is an .mjs file. Exercises the "suffix == mjs"
// branch in src/worker.cpp (importModule path).
var done = false;
var w = new Worker("fixtures/worker_mjs.mjs");
w.onmessage = function (args) {
    if (done) return;
    done = true;
    if (args[0].doubled !== 84) {
        console.error("FAIL: doubled=" + JSON.stringify(args[0]));
        exit(1);
    }
    console.log("worker .mjs: OK");
    w.terminate();
    exit(0);
};
w.postMessage({ value: 42 });

setTimeout(function () {
    if (done) return;
    console.error("FAIL: worker .mjs timeout");
    exit(1);
}, 5000);
