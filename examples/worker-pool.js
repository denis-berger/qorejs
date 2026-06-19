#!/usr/bin/env qorejs
// Worker pool: spawn N workers, round-robin a batch of tasks to them,
// collect results. Demonstrates the natural use case for Worker.
//
// Run: qorejs examples/worker-pool.js
var POOL_SIZE = 3;
var TASKS = [ 2, 3, 5, 7, 11, 13, 17, 19, 23 ];

var taskPath = __dirname + "/worker-pool-task.js";
var pool = [];
for (var i = 0; i < POOL_SIZE; i++) pool.push(new Worker(taskPath));

var pending = TASKS.length;
var results = {};

pool.forEach(function (w, idx) {
    w.onmessage = function (args) {
        var msg = args[0];
        results[msg.input] = msg.squared;
        console.log("worker " + idx + ": " + msg.input + "² = " + msg.squared);
        pending--;
        if (pending === 0) {
            pool.forEach(function (w) { w.terminate(); });
            console.log("done; results:", JSON.stringify(results));
            exit(0);
        }
    };
});

TASKS.forEach(function (n, i) {
    pool[i % POOL_SIZE].postMessage({ input: n });
});
