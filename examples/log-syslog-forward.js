#!/usr/bin/env qorejs
// log-syslog-forward.js — a headless DEVICE forwarding its logs to a real syslog
// collector (rsyslog/syslog-ng, or a plain `nc`) as RFC 5424, via the
// Qore.LogNet connect-mode NetworkBackend. The syslog sibling of
// log-net-forward.js (which sends JSONL).
//
//   Terminal 1 (collector):
//     nc -l 1514                              # ad-hoc TCP listener
//     #   or rsyslog imtcp / syslog-ng on 514 # a real collector
//   Terminal 2 (device):
//     qorejs examples/log-syslog-forward.js 127.0.0.1 1514
//
// Transport defaults to tcp (RFC 6587 newline-delimited). Pass "udp" as the 3rd
// arg for the classic one-datagram-per-record path (RFC 5426 — rsyslog imudp):
//
//   qorejs examples/log-syslog-forward.js 127.0.0.1 514 udp
//
// `facility` selects the RFC 5424 facility (kern/user/daemon/.../local0..7,
// default local0); the PRI a collector sees is facility·8 + severity. HOSTNAME,
// APP-NAME, and PROCID are derived by the backend (machineHostName / argv[0]
// basename / pid). The backend is host-portable (Core+Qml+Network, no qore-core)
// and dials lazily, so nothing is lost at startup.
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
// Optional static filter: e.g. only ship warnings+ from a noisy module.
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

// Give the lazy connect + deferred flush time to drain, then quit.
setTimeout(function () { exit(0); }, 800);
