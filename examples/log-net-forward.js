#!/usr/bin/env qorejs
// log-net-forward.js — a headless DEVICE that forwards its logs to a collector
// over the network, via the Qore.LogNet connect-mode NetworkBackend. Point it at
// a `log-net-collector.js` (or any TCP collector) and every Log record is shipped
// as a JSONL line.
//
//   Terminal 1:  qorejs examples/log-net-collector.js 9099
//   Terminal 2:  qorejs examples/log-net-forward.js 127.0.0.1 9099
//
// The backend is host-portable (Core+Qml+Network, no qore-core); it dials lazily
// and Qt buffers records written before the handshake completes, so nothing is
// lost at startup. This demo logs a handful of records then exits.
var { NetworkBackend } = require('qore:lognet');

var host = argv[1] || "127.0.0.1";
var port = parseInt(argv[2]) || 9099;

var nb = new NetworkBackend();
nb.host = host;
nb.port = port;
nb.format = "json";        // "line" for human-readable; "json" for aggregators
// Optional static filter: e.g. only ship warnings+ from the noisy "poll" module.
// nb.setFilter("poll", "wrn");
Log.addBackend(nb);

console.log("forward: shipping logs to " + host + ":" + port);

var net = Log.get("net");
var sensor = Log.get("sensor");

net.inf("link up");
sensor.inf("temperature", 21.4);
net.wrn("retrying DHCP");
sensor.err("humidity sensor timeout");

// Give the async connect + deferred flush + socket write time to drain, then
// quit. (A real long-running device just keeps logging; the backend ships each
// record as it happens.)
setTimeout(function () {
    console.log("forward: done");
    exit(0);
}, 600);
