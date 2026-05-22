// Spawn a worker whose script throws on load. The main thread must
// remain responsive, and Worker.terminate() must still work.
var w = new Worker("fixtures/worker_throws.js");

// Also confirm a TypeError is raised when posting a non-serializable
// payload (a function). Catches the throw and continues.
var threwOnBadPayload = false;
try {
    w.postMessage(function () {});
} catch (e) {
    threwOnBadPayload = true;
}
if (!threwOnBadPayload) {
    console.error("FAIL: expected postMessage to throw on non-serializable payload");
    exit(1);
}

// Main thread is still alive: a setTimeout fires normally.
setTimeout(function () {
    w.terminate();
    console.log("worker error: OK");
    exit(0);
}, 300);

setTimeout(function () {
    console.error("FAIL: worker error timeout");
    exit(1);
}, 5000);
