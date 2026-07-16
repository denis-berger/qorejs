#!/usr/bin/env qorejs
// log-net-tail.js — a device that BROADCASTS its logs to anyone who dials in,
// using the Qore.LogNet listen-mode NetworkBackend. Instead of the device dialing
// a collector (see log-net-forward.js), the device is the server and you attach
// with a plain TCP client to tail it live:
//
//   Terminal 1:  qorejs examples/log-net-tail.js 9090
//   Terminal 2:  nc 127.0.0.1 9090
//
// PER-CONNECTION FILTER: a client may narrow what IT receives by sending one
// newline-framed JSON control line right after connecting (paste into the `nc`
// session and press Enter):
//
//   {"default":"off","filters":{"net":"inf"}}       # only net, info and up
//   {"default":"wrn"}                               # everything, warnings and up
//   {"filters":{"poll":"off"}}                      # everything except poll
//
// No control line => you get everything (dumb `nc` works). Each client's filter
// is independent; sending a new line replaces that client's filter. Levels:
// dbg/inf/wrn/err plus off/none. Stop with Ctrl-C.
var { NetworkBackend } = require('qore:lognet');

var port = parseInt(argv[1]) || 9090;

var nb = new NetworkBackend();
nb.mode = "listen";
nb.port = port;
nb.format = "line";        // human-readable for `nc` tailing (try "json" too)
Log.addBackend(nb);
nb.start();                // bind now so a client can connect before the first log
console.log("tail: broadcasting logs on tcp/" + port + " — attach with: nc 127.0.0.1 " + port);

// Emit a rotating mix of categories/levels so the filter grammar is easy to try.
var net = Log.get("net");
var poll = Log.get("poll");
var n = 0;
setInterval(function () {
    n++;
    poll.dbg("poll cycle " + n);
    if (n % 3 === 0) net.inf("heartbeat " + n);
    if (n % 5 === 0) net.wrn("link flap " + n);
}, 700);

onSignal("SIGINT",  function () { exit(0); });
onSignal("SIGTERM", function () { exit(0); });
