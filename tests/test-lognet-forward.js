#!/usr/bin/env qorejs
// requires: network lognet
// Drives the example PAIR (log-net-collector.js + log-net-forward.js) as real
// subprocesses: start the collector (--once, so it exits when the device
// disconnects), point a connect-mode forwarder at it, and assert the forwarded
// records land in the collector's stdout. Mirrors test-telnet-repl.js (QProcess
// harness) — dog-foods qorejs's own QProcess to test the network log sink.
var { QTcpServer } = require('qore:network');

var BIN       = new QFileInfo("/proc/self/exe").canonicalFilePath();
var COLLECTOR = __dirname + "/../examples/log-net-collector.js";
var FORWARD   = __dirname + "/../examples/log-net-forward.js";

function fail(msg) { console.error("FAIL:", msg); exit(1); }

// Reserve an ephemeral port for the collector to bind (avoids depending on its
// stdout banner — JsProcess doesn't surface readyReadStandardOutput, quirk #20).
var reserve = new QTcpServer();
if (!reserve.listen("127.0.0.1", 0)) fail("reserve listen");
var port = reserve.serverPort();
reserve.close();

var collector = new QProcess();
var forward   = new QProcess();
var done = false;

function finish(ok, msg) {
    if (done) return;
    done = true;
    try { collector.kill(); } catch (e) {}
    try { forward.kill(); } catch (e) {}
    if (!ok) fail(msg);
    console.log("LOGNET_FORWARD_OK");
    exit(0);
}

// The collector exits (--once) when the forwarder disconnects; read its captured
// stdout then and assert every forwarded record is present.
collector.finished.connect(function () {
    var out = collector.readAllStandardOutput().toString();
    var need = ["link up", "temperature", "retrying DHCP", "humidity sensor timeout"];
    for (var i = 0; i < need.length; i++)
        if (out.indexOf(need[i]) === -1)
            return finish(false, "collector stdout missing '" + need[i] + "':\n" + out);
    // Category tags survive the JSONL round-trip through the collector printer.
    if (out.indexOf("sensor:") === -1 || out.indexOf("net:") === -1)
        return finish(false, "category not printed by collector:\n" + out);
    finish(true);
});

collector.start(BIN, [COLLECTOR, String(port), "--once"]);

// Give the collector time to bind: the device would dial again, but the example ends
// before that.
setTimeout(function () {
    forward.start(BIN, [FORWARD, "127.0.0.1", String(port)]);
}, 500);

setTimeout(function () { finish(false, "timeout (port=" + port + ")"); }, 8000);
