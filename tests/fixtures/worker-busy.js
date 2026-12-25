// Blocks its own thread for args[0] ms, then says which thread it was.
onmessage = function (args) {
    var end = Date.now() + args[0];
    while (Date.now() < end) {}
    postMessage(new QFileInfo("/proc/thread-self").canonicalFilePath());
};
