#!/usr/bin/env qorejs
// Sends its log to a syslog server, as RFC 5424. log-net-forward.js sends JSON.
//
//   nc -l 1514                                                    # or rsyslog, syslog-ng
//   qorejs examples/log-syslog-forward.js 127.0.0.1 1514          # TCP, a record per line
//   qorejs examples/log-syslog-forward.js 127.0.0.1 514 udp       # a record per datagram
//
// Host, program and pid are filled in. It connects with the first record, so none is lost.
var { NetworkBackend } = require('qore:lognet');

var host = argv[1] || "127.0.0.1";
var port = parseInt(argv[2]) || 1514;
var transport = argv[3] === "udp" ? "udp" : "tcp";

var nb = new NetworkBackend();
nb.host = host;
nb.port = port;
nb.transport = transport;
nb.format = "syslog";
nb.facility = "local0";        // kern/user/daemon/auth/.../local0..local7
// For less of one category:
// nb.setFilter("poll", "wrn");
Log.addBackend(nb);

console.log("syslog-forward: RFC 5424 " + transport.toUpperCase() + " -> " +
            host + ":" + port + " (facility=" + nb.facility + ")");

var net = Log.get("net");
var sensor = Log.get("sensor");

net.inf("link up");
sensor.dbg("polling sensors");
net.wrn("high temperature on core0");
sensor.err("sensor bus read failed");
net.inf("shutdown clean");

// Time to connect and send.
setTimeout(function () { exit(0); }, 800);
