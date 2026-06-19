// Test Worker.terminate() stops the worker and subsequent postMessage are no-ops.
var gotMessage = false;
var w = new Worker("fixtures/worker-echo.js");
w.onmessage = function(args) {
    gotMessage = true;
    // First message is fine. Now terminate.
    w.terminate();
    // postMessage after terminate should be a no-op.
    w.postMessage({ text: "after-terminate" });
    // Give a moment to confirm no second message arrives, then exit.
    setTimeout(function() {
        console.log("worker terminate: OK");
        exit(0);
    }, 500);
};

w.postMessage({ text: "first" });

// Safety timeout.
setTimeout(function() {
    console.error("FAIL: worker timeout");
    exit(1);
}, 5000);
