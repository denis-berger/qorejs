#!/usr/bin/env qorejs
// For test-rtt-lifetime.sh: opens a session, and nothing else that would keep the process alive.
// No setTimeout or QTimer here: they would.
//
//   argv[1] = port of rtt-fake-server.js
//   argv[2] = "close" to close the session at once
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
