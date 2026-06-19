// Test Worker: postMessage round-trip.
var done = false;
var w = new Worker("fixtures/worker-echo.js");
w.onmessage = function(args) {
    if (done) return;
    done = true;
    var data = args[0];
    if (data.echo !== "hello") {
        console.error("FAIL: echo=" + JSON.stringify(data));
        exit(1);
    }
    console.log("worker round-trip: OK");
    w.terminate();
    exit(0);
};
w.postMessage({ text: "hello" });

// Safety timeout.
setTimeout(function() {
    if (done) return;
    console.error("FAIL: worker timeout");
    w.terminate();
    exit(1);
}, 5000);
