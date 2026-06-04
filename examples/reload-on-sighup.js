#!/usr/bin/env qorejs
// Daemon-style script: reloads config on SIGHUP, exits on SIGTERM/SIGINT.
// Demonstrates registering multiple signals without interfering with each other.
//
// Usage: qorejs examples/reload-on-sighup.js
// Then:  kill -HUP <pid>    # reload
//        kill -TERM <pid>   # shutdown

var iteration = 0;

function loadConfig() {
    iteration++;
    console.log("config loaded (iteration " + iteration + ")");
}

loadConfig();

onSignal("SIGHUP", function () {
    console.log("SIGHUP: reloading config");
    loadConfig();
});

onSignal("SIGTERM", function () {
    console.log("SIGTERM: shutting down cleanly after " + iteration + " load(s)");
    exit(0);
});

onSignal("SIGINT", function () {
    console.log("SIGINT: shutting down cleanly after " + iteration + " load(s)");
    exit(0);
});

// Get our PID for the user's convenience.
var f = new QFile("/proc/self/stat");
f.open(QIODevice.ReadOnly);
var pid = f.readAll().toString().split(" ")[0];
f.close();
console.log("daemon running (PID " + pid + ") — SIGHUP to reload, SIGTERM/SIGINT to stop");
