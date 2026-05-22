// Worker script for worker-demo.js example.
onmessage = function(args) {
    var data = args[0];
    postMessage({ answer: data.value * 2 });
};
