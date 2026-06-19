// Worker script — echoes messages back with "echo:" prefix.
onmessage = function(args) {
    var data = args[0];
    postMessage({ echo: data.text });
};
