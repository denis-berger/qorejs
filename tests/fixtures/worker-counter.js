// Worker script that processes numbers and sends results back.
onmessage = function(args) {
    var data = args[0];
    var result = data.value * 2;
    postMessage({ result: result, original: data.value });
};
