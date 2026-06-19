// Echoes the received payload verbatim back to the main thread.
onmessage = function (args) {
    postMessage(args[0]);
};
