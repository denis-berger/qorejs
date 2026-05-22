// Worker for worker-pool.js. Squares incoming numbers.
onmessage = function (args) {
    var n = args[0].input;
    postMessage({ input: n, squared: n * n });
};
