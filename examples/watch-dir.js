#!/usr/bin/env qorejs
// Watch a directory for changes. Press Ctrl-C (or wait 30s) to stop.
// Showcases: QFileSystemWatcher, signalToPromise, async lifecycle.
//
//   qorejs examples/watch-dir.js          # watch current dir
//   qorejs examples/watch-dir.js /tmp     # watch /tmp
const watchPath = argv[1] || ".";

const w = new QFileSystemWatcher();
if (!w.addPath(watchPath)) {
    console.error("cannot watch:", watchPath);
    exit(1);
}

console.log("watching:", watchPath);
console.log("(will auto-stop after 30 s)");

w.directoryChanged.connect(function (path) {
    console.log("changed:", path);
});
w.fileChanged.connect(function (path) {
    console.log("file:", path);
});

// Auto-stop after 30 s
setTimeout(function () {
    console.log("done.");
    exit(0);
}, 30000);
