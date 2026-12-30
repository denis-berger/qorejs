#!/usr/bin/env qorejs
// QFileSystemWatcher: directoryChanged comes for the first file in a folder and for the second.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

// Create a temp directory to watch.
const base    = new QDir("/tmp");
const dirName = "qorejs-test-fsw-" + Date.now();
const watchDir = "/tmp/" + dirName;
assert(base.mkdir(dirName), "create watch dir");

const watcher = new QFileSystemWatcher();
assert(watcher.addPath(watchDir),                               "addPath");
assert(watcher.directories().indexOf(watchDir) >= 0,           "directories() lists watchDir");

// First change: create a file inside the watched directory.
const p1 = signalToPromise(watcher, "directoryChanged");
const tf = new QFile(watchDir + "/trig.txt");
assert(tf.open(QIODevice.WriteOnly), "create trigger file");
tf.close();

p1.then(function(args) {
    assert(args[0] === watchDir, "directoryChanged arg 1: " + args[0]);

    // Second change: remove the file — must fire directoryChanged again.
    const p2 = signalToPromise(watcher, "directoryChanged");
    assert(tf.remove(), "remove trigger file");
    return p2;
}).then(function(args) {
    assert(args[0] === watchDir, "directoryChanged arg 2: " + args[0]);

    // Stop watching and clean up.
    assert(watcher.removePath(watchDir),        "removePath");
    assert(watcher.directories().length === 0,  "directories() empty after remove");
    assert(base.rmdir(dirName),                 "cleanup: rmdir");

    console.log("OK: qfilesystemwatcher");
    exit(0);
});

// Safety: if either change is missed, don't hang the test suite.
setTimeout(function () {
    console.error("FAIL: qfilesystemwatcher timed out");
    exit(1);
}, 5000);
