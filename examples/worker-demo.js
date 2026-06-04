// Worker demo — spawn a worker, send it data, receive results.
// Run: qorejs examples/worker-demo.js
var w = new Worker(__dirname + "/worker_task.js");
w.onmessage = function(args) {
    var data = args[0];
    console.log("Worker replied:", JSON.stringify(data));
    w.terminate();
    exit(0);
};
w.postMessage({ value: 21 });

setTimeout(function() {
    console.error("Worker timeout");
    exit(1);
}, 5000);
