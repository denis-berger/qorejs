#!/usr/bin/env qorejs
// Sends its log to everybody who connects:
//
//   qorejs examples/log-net-tail.js 9090
//   nc 127.0.0.1 9090
//
// A client can ask for less, for itself, with a line of JSON (type it into nc):
//
//   {"default":"off","filters":{"net":"inf"}}       # only net, info and up
//   {"default":"wrn"}                               # everything, warnings and up
//   {"filters":{"poll":"off"}}                      # everything except poll
//
// The levels are dbg, inf, wrn, err, and off. log-net-forward.js connects by itself instead.
var { NetworkBackend } = require('qore:lognet');

var port = parseInt(argv[1]) || 9090;

var nb = new NetworkBackend();
nb.mode = "listen";
nb.port = port;
nb.format = "line";        // human-readable for `nc` tailing (try "json" too)
Log.addBackend(nb);
nb.start();                // bind now so a client can connect before the first log
console.log("tail: broadcasting logs on tcp/" + port + " — attach with: nc 127.0.0.1 " + port);

// Several categories and levels, to try it with.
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
