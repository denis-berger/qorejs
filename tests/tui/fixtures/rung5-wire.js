#!/usr/bin/env qorejs
// requires: httpserver
// Raw-WebSocket driver for the rung-5 server behaviors (no Device proxy module):
// dump filtering, type fidelity, method args, method error, read-only refusal,
// provenance suppression, single-client refusal, and reconnect. Prints
// RUNG5_WIRE_OK on all-pass; exits 1 on the first failure.
//   qorejs tests/tui/fixtures/rung5-wire.js host:port
var { WebSocket } = require('qore:httpserver');

var HOST = argv[1] || "127.0.0.1:4242";
var WS = "ws://" + HOST + "/device";
function fail(m) { console.error("FAIL:", m); exit(1); }
function pass(m) { console.log("  pass:", m); }

var main = new WebSocket();
var readonlyDone = false;
var ledEcho = false;

main.message.connect(function (text) {
    var f = JSON.parse(text);
    if (f.t === "prop" && f.name === "ledOn") ledEcho = true;   // must never happen for our own write

    if (f.t === "dump") {
        // #3 dump filter: the device's Timer prop (_tick) must not leak; scalars present
        if ("_tick" in f.props) fail("_tick object leaked into dump");
        ["systemDescription", "cpuTemperature", "ledOn", "model"].forEach(function (k) {
            if (!(k in f.props)) fail("dump missing " + k);
        });
        pass("dump filter (no _tick; scalars present)");
        // #11 type fidelity across the JSON round-trip
        if (typeof f.props.systemDescription !== "string") fail("desc not string");
        if (typeof f.props.cpuTemperature !== "number") fail("cpu not number");
        if (typeof f.props.ledOn !== "boolean") fail("ledOn not boolean");
        pass("type fidelity (string/number/boolean)");
        // #9 method args round-trip
        main.send(JSON.stringify({ t: "call", rid: 9, id: 0, method: "echo", args: ["x", "y"] }));
        return;
    }
    if (f.t === "ret" && f.rid === 9) {
        if (f.value !== "x:y") fail("echo returned " + JSON.stringify(f.value));
        pass("method args round-trip");
        // #5 method error path
        main.send(JSON.stringify({ t: "call", rid: 5, id: 0, method: "boom", args: [] }));
        return;
    }
    if (f.t === "ret" && f.rid === 5) {
        if (!f.error) fail("boom() did not report an error");
        pass("method error path (" + f.error + ")");
        // #7 read-only refusal
        main.send(JSON.stringify({ t: "set", id: 0, name: "model", value: "HACK" }));
        return;
    }
    if (f.t === "error" && !readonlyDone) {
        readonlyDone = true;
        pass("read-only refusal (" + f.msg + ")");
        // #6 provenance suppression: our own write must not echo back
        ledEcho = false;
        main.send(JSON.stringify({ t: "set", id: 0, name: "ledOn", value: true }));
        setTimeout(function () {
            if (ledEcho) fail("ledOn echoed back to writer (suppression broken)");
            pass("provenance suppression (no echo)");
            secondPeer();
        }, 900);
        return;
    }
});

function secondPeer() {
    // #4 a second concurrent client is SERVED (§10.5 multi-client), and
    //    provenance is per-peer: a write by `main` reaches `b` but not `main`.
    //    The two halves have to be checked together — a device that echoed to
    //    nobody would pass the suppression check above on its own.
    var b = new WebSocket();
    var gotIface = false, gotDump = false, sawWrite = false;
    b.message.connect(function (text) {
        var f = JSON.parse(text);
        if (f.t === "error") fail("second concurrent client refused: " + f.msg);
        if (f.t === "iface") gotIface = true;
        if (f.t === "dump") {
            gotDump = true;
            pass("second concurrent client served (iface + dump)");
            // main writes; b must see it, main must not (ledEcho stays false).
            ledEcho = false;
            main.send(JSON.stringify({ t: "set", id: 0, name: "ledOn", value: false }));
            setTimeout(function () {
                if (!sawWrite) fail("peer B never saw peer A's write (no cross-peer fan-out)");
                if (ledEcho) fail("ledOn echoed back to its writer with two peers connected");
                pass("cross-peer fan-out (B sees A's write, A does not)");
                b.close();
                reconnect();
            }, 900);
        }
        if (f.t === "prop" && f.name === "ledOn" && f.value === false) sawWrite = true;
    });
    b.error.connect(function (e) { fail("second peer socket error: " + e); });
    b.open(WS);
    setTimeout(function () {
        if (!gotIface || !gotDump) fail("second concurrent client got no iface/dump");
    }, 4000);
}

function reconnect() {
    // #2 close main, reconnect fresh — must get a new dump AND resumed streaming
    main.close();
    setTimeout(function () {
        var c = new WebSocket();
        var gotDump = false, gotStream = false;
        c.message.connect(function (text) {
            var f = JSON.parse(text);
            if (f.t === "dump") gotDump = true;
            if (f.t === "prop" && f.name === "cpuTemperature") gotStream = true;
            if (gotDump && gotStream) { pass("reconnect works"); c.close(); console.log("RUNG5_WIRE_OK"); setTimeout(function () { exit(0); }, 200); }
        });
        c.open(WS);
    }, 300);
}

main.error.connect(function (e) { fail("main socket error: " + e); });
main.open(WS);
setTimeout(function () { fail("timeout"); }, 15000);
