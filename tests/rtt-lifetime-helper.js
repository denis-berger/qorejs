#!/usr/bin/env qorejs
// Helper for test-rtt-lifetime.sh — NOT a test itself (the runner only
// auto-discovers test-*.js).
//
//   argv[1] = port of the fake RTT server (rtt-fake-server.js, another process)
//   argv[2] = "close" to close the session before the top level ends
//
// Opens a TCP RTT session and then lets the top level finish with NO other async
// work outstanding, so whether the process stays alive is decided entirely by
// whether the session retained the EventTracker.
//
// Deliberately uses no setTimeout and no QTimer: both retain the tracker
// themselves (lib/qore-runtime/timers, js-timer.cpp:28-36), which would mask
// exactly the thing under test. For the same reason the listener lives in
// another process — see rtt-fake-server.js.
var { RttSession } = require("qore:jlink");

function die(m) { console.error("FAIL:", m); exit(1); }

var port = parseInt(argv[1], 10);
if (!port) die("usage: rtt-lifetime-helper.js <port> [close]");

var s = new RttSession();
var ports = {};
ports[0] = port;
if (!s.open({ transport: "tcp", host: "127.0.0.1", ports: ports }))
    die("open: " + s.errorString);

if (argv[2] === "close") {
    s.close();
    console.log("CLOSED");
} else {
    console.log("OPEN");
}
