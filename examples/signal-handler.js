#!/usr/bin/env dosjs
// Daemon-style script: waits for SIGTERM or SIGINT, then exits.
// Demonstrates the onSignal() API for graceful shutdown.
//
// Usage: dosjs examples/signal-handler.js
// Then: kill -TERM <pid>

console.log("signal-handler started (PID from /proc/self)");
console.log("send SIGTERM or SIGINT to shut down gracefully");

onSignal("SIGTERM", function () {
    console.log("received SIGTERM, shutting down");
    exit(0);
});

onSignal("SIGINT", function () {
    console.log("received SIGINT, shutting down");
    exit(0);
});
