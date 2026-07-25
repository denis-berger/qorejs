#!/usr/bin/env qorejs
// requires: httpserver
// Rung-5 device-state seam — SERVER half (tui-remote.md §6.1, POC).
//
// Loads a real device .qml headless, exposes its QMetaObject state over one
// Qore.HttpServer WebSocket. Streams property changes, relays a signal, answers
// method calls, and accepts property writes. No UI here — the client renders.
//
// Run:  qorejs examples/device/serve-state.js examples/device/device.qml [host:port]
//
// Wire (JSON text frames, one message = one frame):
//   down: {t:"dump",id,props}  {t:"prop",id,name,value}  {t:"sig",id,name,args}
//         {t:"ret",rid,value,error}  {t:"error",msg}
//   up:   {t:"call",rid,id,method,args}  {t:"set",id,name,value}
//
// No async/await (V4, quirk #2) — plain callbacks.
var { HttpServer } = require('qore:httpserver');

// --- args ---
var qmlName = argv[1] || "";
if (!qmlName) { print("usage: qorejs serve-state.js <device.qml> [host:port]"); exit(1); }
var bind = argv[2] || "0.0.0.0:4242";
var colon = bind.lastIndexOf(":");
var host = (colon >= 0) ? bind.slice(0, colon) : "0.0.0.0";
var port = parseInt((colon >= 0) ? bind.slice(colon + 1) : bind, 10);
if (isNaN(port) || port < 0 || port > 65535) { print("invalid host:port '" + bind + "'"); exit(1); }

// The device this POC exposes uses a fixed object id 0 (single instance).
var OBJECT_ID = 0;
// schemaOf reflects properties only; signals are declared here for the POC.
var SIGNALS = ["temperatureAlarm"];

// --- load the real device ---
function qmlUrl(name) {
    var abs = (name.charAt(0) === "/") ? name : new QDir(name).absolutePath();
    return "file://" + abs;
}
var comp = Qt.createComponent(qmlUrl(qmlName));
if (comp.status === 3 /* Error */) { print("cannot load", qmlName, ":", comp.errorString()); exit(1); }
var device = comp.createObject(null);
if (!device) { print("createObject failed:", comp.errorString()); exit(1); }

// Property schema: { name: {type, readOnly, notify?} }  (repl core, see CLAUDE.md).
// Keep only wire-serializable scalar state: object-typed props (e.g. the
// device's Timer, which schemaOf's fallback mistypes as "string") would blow up
// JSON.stringify (quirk #26, circular). Test the live value, not the schema
// type. Drop leading-underscore internals and inherited objectName noise.
function isScalar(v) { var t = typeof v; return t === "string" || t === "number" || t === "boolean"; }
var schema = repl.schemaOf(device);
var propNames = Object.keys(schema).filter(function (n) {
    return n !== "objectName" && n.charAt(0) !== "_" && isScalar(device[n]);
});

// --- console logging ---
// print() -> stdout via Qt's message handler (quirk #8). QOREJS_SERVE_QUIET=1
// silences the per-tick property stream (keeps connect/call/set/signal lines).
var QUIET = Sys.getenv("QOREJS_SERVE_QUIET") === "1";
function stamp() { return new Date().toISOString().slice(11, 23); }
function log() { print(stamp(), Array.prototype.join.call(arguments, " ")); }
log("schema:", JSON.stringify(propNames), "signals:", JSON.stringify(SIGNALS));

// --- serve ---
var server = new HttpServer();
var active = null;   // single-client guard (§10.5)

server.ws('/device', function (ws) {
    if (active) {                                   // refuse a 2nd client
        ws.send(JSON.stringify({ t: "error", msg: "device busy (single client)" }));
        ws.close(4002, "busy");
        return;
    }
    active = ws;
    log("▲ client connected from", ws.peerAddress ? ws.peerAddress() : "?");
    var suppress = {};       // prop -> true: skip echoing a client-originated write
    var closed = false;      // guard: device signals may fire after disconnect
    var conns = [];          // {sig, fn} device-signal connections to tear down

    function sendFrame(f) {
        if (closed) return;                         // socket gone; drop late frames
        if (f.t !== "prop" || !QUIET) log("▶", JSON.stringify(f));
        ws.send(JSON.stringify(f));
    }
    // Connect a device signal AND remember it, so ws.closed can disconnect it —
    // otherwise the handler keeps firing send() on a self-deleted socket, and a
    // later client would get duplicate connections.
    function track(sig, fn) { sig.connect(fn); conns.push({ sig: sig, fn: fn }); }

    // 1) full dump on connect (§10.6)
    var dump = {};
    propNames.forEach(function (n) { dump[n] = device[n]; });
    sendFrame({ t: "dump", id: OBJECT_ID, props: dump });

    // 2) stream property changes via each prop's NOTIFY signal
    propNames.forEach(function (n) {
        var sig = schema[n].notify;
        if (!sig || !device[sig] || !device[sig].connect) return;
        track(device[sig], function () {
            if (suppress[n]) return;                // provenance suppression
            sendFrame({ t: "prop", id: OBJECT_ID, name: n, value: device[n] });
        });
    });

    // 3) relay declared signals
    SIGNALS.forEach(function (s) {
        if (!device[s] || !device[s].connect) return;
        track(device[s], function () {
            var args = Array.prototype.slice.call(arguments);
            sendFrame({ t: "sig", id: OBJECT_ID, name: s, args: args });
        });
    });

    // 4) inbound frames
    ws.message.connect(function (text) {
        var f;
        try { f = JSON.parse(text); } catch (e) { return; }
        log("◀", text);
        if (f.t === "call") {
            var res = { t: "ret", rid: f.rid, value: null, error: "" };
            try {
                var fn = device[f.method];
                if (typeof fn !== "function") throw new Error("no method " + f.method);
                res.value = fn.apply(device, f.args || []);
            } catch (e) { res.error = String(e && e.message || e); }
            sendFrame(res);
        } else if (f.t === "set") {
            var meta = schema[f.name];
            if (!meta) { sendFrame({ t: "error", msg: "no property " + f.name }); return; }
            if (meta.readOnly) { sendFrame({ t: "error", msg: f.name + " is read-only" }); return; }
            // Suppress the NOTIFY this write is about to fire. QML property
            // NOTIFY emits synchronously inside the assignment below, so the
            // echo is suppressed by the time it returns — clear the flag inline,
            // not on a 0-timer (that left it set across a tick and could wrongly
            // suppress a device-originated change to the same property).
            suppress[f.name] = true;
            device[f.name] = f.value;
            delete suppress[f.name];
            log("  set", f.name, "=", JSON.stringify(f.value), "(echo suppressed)");
        }
    });

    ws.closed.connect(function () {
        closed = true;
        conns.forEach(function (c) { c.sig.disconnect(c.fn); });  // stop streaming
        conns = [];
        if (active === ws) active = null;
        log("▼ client gone — waiting for the next");
    });
});

var bound = server.listen(host, port);
if (!bound || bound < 0) { print("listen failed on " + host + ":" + port); exit(1); }
// Line the client/test greps for the chosen port (mirrors serve-host.js).
print("serving " + qmlName + " on " + host + ":" + bound + " — waiting for clients");
