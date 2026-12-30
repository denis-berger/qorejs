#!/usr/bin/env qorejs
// Sends its log to a collector, as lines of JSON:
//
//   qorejs examples/log-net-collector.js 9099
//   qorejs examples/log-net-forward.js 127.0.0.1 9099
//
// It connects with the first record, and what is logged until then is not lost.
var { NetworkBackend } = require('qore:lognet');

var host = argv[1] || "127.0.0.1";
var port = parseInt(argv[2]) || 9099;

var nb = new NetworkBackend();
nb.host = host;
nb.port = port;
nb.format = "json";        // "line" for human-readable; "json" for aggregators
// For less of one category:
// nb.setFilter("poll", "wrn");
Log.addBackend(nb);

console.log("forward: shipping logs to " + host + ":" + port);

var net = Log.get("net");
var sensor = Log.get("sensor");

net.inf("link up");
sensor.inf("temperature", 21.4);
net.wrn("retrying DHCP");
sensor.err("humidity sensor timeout");

// Time to connect and send.
setTimeout(function () {
    console.log("forward: done");
    exit(0);
}, 600);
