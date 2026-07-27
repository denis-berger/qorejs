// qorejs `--serve-state` host — embedded (qrc:/qorejs/serve-state-host.js),
// driven by runServeState() in remote-mode.cpp. The rung-5 device-state seam,
// SERVER half (plans/tui-remote.md §6.1).
//
// Loads a real device .qml headless, exposes its QMetaObject state over one
// Qore.HttpServer WebSocket. Streams property changes, relays a signal, answers
// method calls, and accepts property writes. No UI here — the client renders.
//
// argv (set by runServeState): argv[1] = device .qml, argv[2] = optional
// host:port (default 0.0.0.0:4242). Needs the OPTIONAL Qore.HttpServer plugin —
// a build without QOREJS_BUILD_HTTPSERVER throws at the require below.
//
// Wire (JSON text frames, one message = one frame):
//   down: {t:"iface",id,name,hash,iface}  {t:"dump",id,props}
//         {t:"prop",id,name,value}  {t:"sig",id,name,args}
//         {t:"ret",rid,value,error}  {t:"error",msg}
//         {t:"log",rec:{level,category,file,line,time,msg}}
//   up:   {t:"call",rid,id,method,args}  {t:"set",id,name,value}
//         {t:"logfilter",default,filters}
//
// `iface` is repl.interfaceOf's InterfaceDesc (tui-remote §7) filtered down to
// what this server actually exposes — the client generates its proxy from it
// (lib/device-proxy.js) and cannot reproduce the filter itself (the streamable
// test needs live values). `name` is the proxy TYPE name; `hash` is the §10.14
// version guard.
//
// No async/await (V4, quirk #2) — plain callbacks.
var { HttpServer } = require('qore:httpserver');

// exit() is DEFERRED (quirk #7): it schedules the loop's exit and returns, so
// the statement after it still runs. Every failure path therefore has to unwind
// itself — hence one `return fail(msg)` idiom and a main() to return out of.
// Without it a rejected host:port would go on to load the device, attempt the
// bind, and print the "serving …" readiness line a harness greps for.
function fail(msg) { print(msg); exit(1); }

// The category the dispatch plane files a print() from THIS file under —
// discovered (log one record, read the ring's tail) instead of hardcoded, since
// it derives from the file's name by inference (quirk #35) and a rename would
// silently break a hardcoded stem. Probed ONCE at startup: the ring is
// process-global and the message handler runs on the EMITTING thread, so a
// Worker logging inside this window would both take the tail and lose its
// stderr line to muteChain. One narrow window at startup, before any client or
// worker exists, is the containment.
function discoverOwnCategory() {
    // The probe record must not reach the terminal (a stray blank line in a
    // stdout a harness greps), so mute the stderr chain across it.
    Log.muteChain(true);
    print("");                                   // one record, in our own category
    Log.muteChain(false);
    var h = Log.history();
    return h.length ? h[h.length - 1].category : "default";
}

// Mute this host's own narration on `backend`. Applied at startup, again after
// every client-supplied `logfilter` (an exact key beats a mute, so a hostile
// peer could otherwise re-enable the ▶/◀ frame echoes and read back the method
// names, args and paths they carry), and again when a client goes away.
function muteOwn(backend, cat) {
    backend.setFilter(cat, "off");
    backend.setFilter("default", "off");         // records with no usable file
}

function main() {
    // --- args ---
    var qmlName = argv[1] || "";
    if (!qmlName) return fail("usage: qorejs --serve-state <device.qml> [host:port]");
    var bind = argv[2] || "0.0.0.0:4242";
    var colon = bind.lastIndexOf(":");
    var host = (colon >= 0) ? bind.slice(0, colon) : "0.0.0.0";
    var port = parseInt((colon >= 0) ? bind.slice(colon + 1) : bind, 10);
    if (isNaN(port) || port < 0 || port > 65535)
        return fail("invalid host:port '" + bind + "'");

    // The device this POC exposes uses a fixed object id 0 (single instance).
    var OBJECT_ID = 0;

    // --- load the real device ---
    function qmlUrl(name) {
        var abs = (name.charAt(0) === "/") ? name : new QDir(name).absolutePath();
        return "file://" + abs;
    }
    var comp = Qt.createComponent(qmlUrl(qmlName));
    if (comp.status === 3 /* Error */)
        return fail("cannot load " + qmlName + ": " + comp.errorString());
    var device = comp.createObject(null);
    if (!device) return fail("createObject failed: " + comp.errorString());

    // --- introspect: the QMetaObject IS the interface AND the ACL (§10.7) ---
    // repl.interfaceOf gives the full InterfaceDesc — properties WITH their real
    // metaobject types, plus signals, methods and enums. Declared-only by default,
    // so QObject noise (objectName/deleteLater/destroyed) never reaches the wire.
    var iface = repl.interfaceOf(device);

    // Stream only wire-serializable scalar state. Decide by the DECLARED type: an
    // object-valued property (the device's `property var _tick: Timer {}`) would
    // blow up JSON.stringify (quirk #26, circular). `var` properties come through as
    // QVariant, whose declared type says nothing — those alone fall back to a live
    // value check. Leading `_` stays the document-internal convention.
    var WIRE_TYPES = {
        bool: 1, int: 1, uint: 1, short: 1, ushort: 1, char: 1, uchar: 1,
        long: 1, ulong: 1, qlonglong: 1, qulonglong: 1, double: 1, float: 1,
        QString: 1
    };
    function isScalar(v) { var t = typeof v; return t === "string" || t === "number" || t === "boolean"; }
    // The leading `_` is the document-internal convention, and it has to hold
    // for METHODS as much as for properties: the method list is an ACL, so an
    // unfiltered `_readFile(path)` helper would be callable by any client (the
    // client codegen drops `_` names, so such a call can only ever come from a
    // hostile peer). Signals go the same way for consistency — an internal
    // signal is not part of the published interface.
    function internal(m) { return m.name.charAt(0) === "_"; }
    function streamable(p) {
        if (internal(p)) return false;
        if (WIRE_TYPES[p.type] || p.enumType) return true;
        return p.type === "QVariant" && isScalar(device[p.name]);
    }
    var props = iface.properties.filter(streamable);
    var propNames = props.map(function (p) { return p.name; });
    var writable = {};                 // name -> true for a remotely settable prop
    props.forEach(function (p) { if (p.writable) writable[p.name] = true; });
    var notifyOf = {};                 // name -> NOTIFY signal name
    props.forEach(function (p) { if (p.notify) notifyOf[p.name] = p.notify; });
    // A method allow-list, so an inbound `call` can't reach an arbitrary callable
    // property on the device object — the metaobject bounds methods as well as
    // properties.
    var wireMethods = iface.methods.filter(function (m) { return !internal(m); });
    var methods = {};
    wireMethods.forEach(function (m) { methods[m.name] = true; });
    var wireSignals = iface.signals.filter(function (s) { return !internal(s); });
    var signals = wireSignals.map(function (s) { return s.name; });

    // What actually goes on the wire: the exposed projection, not the raw walk. The
    // client generates its proxy from exactly this, so it declares exactly the
    // members the server will stream, call and accept.
    var wireIface = {
        typeName: iface.typeName,
        properties: props,
        signals: wireSignals,
        methods: wireMethods,
        enums: iface.enums
    };

    // The proxy TYPE name. interfaceOf reports the runtime metaobject name of a QML
    // document ("QObject_QML_4") — generated and meaningless to a client — so the
    // device names itself via objectName, falling back to the file stem.
    function typeNameFor() {
        if (device.objectName) return device.objectName;
        var stem = new QFileInfo(qmlName).baseName();
        return stem.charAt(0).toUpperCase() + stem.slice(1);
    }
    var exportName = typeNameFor();

    // §10.14 version guard: the client remembers this hash and refuses to keep
    // running against a device whose interface changed under it. Deterministic —
    // interfaceOf emits declaration order, so JSON.stringify is stable.
    var ifaceHash = QCryptographicHash.hashHex(JSON.stringify(wireIface),
                                               QCryptographicHash.Sha256);

    // §7: a non-CONSTANT property with no NOTIFY cannot stream — the client would
    // hold the connect-time value forever. Warn so the device author knows.
    var stale = props.filter(function (p) { return !p.notify && !p.constant; })
                     .map(function (p) { return p.name; });

    // --- console logging ---
    // print() -> stdout via Qt's message handler (quirk #8). QOREJS_SERVE_QUIET=1
    // silences the per-tick property stream (keeps connect/call/set/signal lines).
    var QUIET = Sys.getenv("QOREJS_SERVE_QUIET") === "1";
    function stamp() { return new Date().toISOString().slice(11, 23); }
    function log() { print(stamp(), Array.prototype.join.call(arguments, " ")); }
    log("interface:", exportName, "(" + iface.typeName + ")", "hash:", ifaceHash.slice(0, 12),
        "props:", JSON.stringify(propNames),
        "signals:", JSON.stringify(signals),
        "methods:", JSON.stringify(Object.keys(methods)));
    if (stale.length)
        log("WARN: no NOTIFY and not CONSTANT — the client will see a stale value:",
            stale.join(", "));

    // --- serve ---
    var server = new HttpServer();
    var active = null;   // single-client guard (§10.5)

    // --- log channel (§6.4) ---
    // The device's log records ride the SAME WebSocket as its state, as a
    // distinct frame type — no second socket, no second port to open on an
    // embedded target. A CallbackBackend is the whole device side: LogCore fans
    // records to it on the main thread (deferred), we frame and send.
    //
    // Registered ONCE, for process lifetime (addBackend takes ownership), and
    // idle when nobody is connected — records still reach the ring/stderr, they
    // just aren't shipped. `sending` closes the one loop this creates: a failing
    // ws.send warns, that warning is a record, which would be sent, which would
    // warn… (CallbackBackend has the same guard one level down; both are cheap).
    var sending = false;
    var logBackend = Log.callbackBackend(function (rec) {
        if (!active || sending) return;
        sending = true;
        try { active.send(JSON.stringify({ t: "log", rec: rec })); } catch (e) { /* socket gone */ }
        sending = false;
    });
    // This server's OWN print() narration — the ▶/◀ frame echoes above all —
    // is not device state and must never go on the wire (shipping a frame echo
    // makes every frame log a frame; the echoes also carry method names, args
    // and paths a peer has no business reading). Its category is discovered
    // rather than hardcoded — see discoverOwnCategory.
    var ownCat = discoverOwnCategory();
    muteOwn(logBackend, ownCat);
    Log.addBackend(logBackend);
    log("log channel: shipping device records (muting own category '" + ownCat + "')");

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

        // 0) the interface, before any state: what the client builds its proxy from.
        //    QUIET-able — it is long and unchanging.
        var ifaceFrame = { t: "iface", id: OBJECT_ID, name: exportName,
                           hash: ifaceHash, iface: wireIface };
        if (QUIET) ws.send(JSON.stringify(ifaceFrame));
        else sendFrame(ifaceFrame);

        // 1) full dump on connect (§10.6)
        var dump = {};
        propNames.forEach(function (n) { dump[n] = device[n]; });
        sendFrame({ t: "dump", id: OBJECT_ID, props: dump });

        // 2) stream property changes via each prop's NOTIFY signal
        propNames.forEach(function (n) {
            var sig = notifyOf[n];
            if (!sig || !device[sig] || !device[sig].connect) return;
            track(device[sig], function () {
                if (suppress[n]) return;                // provenance suppression
                sendFrame({ t: "prop", id: OBJECT_ID, name: n, value: device[n] });
            });
        });

        // 3) relay declared signals (property NOTIFY signals are not among them —
        //    interfaceOf keeps those on properties[].notify, streamed at step 2)
        signals.forEach(function (s) {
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
                    // The declared method set is the ACL: without this check any
                    // callable property on the device object would be reachable.
                    if (!methods[f.method]) throw new Error("no method " + f.method);
                    var fn = device[f.method];
                    if (typeof fn !== "function") throw new Error("no method " + f.method);
                    res.value = fn.apply(device, f.args || []);
                } catch (e) { res.error = String(e && e.message || e); }
                sendFrame(res);
            } else if (f.t === "set") {
                // Validate against the STREAMED set, not every readable property: a
                // property the client never sees is not one it may write.
                if (propNames.indexOf(f.name) < 0) {
                    sendFrame({ t: "error", msg: "no property " + f.name }); return;
                }
                if (!writable[f.name]) {
                    sendFrame({ t: "error", msg: f.name + " is read-only" }); return;
                }
                // Suppress the NOTIFY this write is about to fire. QML property
                // NOTIFY emits synchronously inside the assignment below, so the
                // echo is suppressed by the time it returns — clear the flag inline,
                // not on a 0-timer (that left it set across a tick and could wrongly
                // suppress a device-originated change to the same property).
                suppress[f.name] = true;
                device[f.name] = f.value;
                delete suppress[f.name];
                log("  set", f.name, "=", JSON.stringify(f.value), "(echo suppressed)");
            } else if (f.t === "logfilter") {
                // The client narrows its own log subscription (§6.4), same
                // control shape as Qore.LogNet's listen mode: {default, filters}
                // with "dbg"/"inf"/"wrn"/"err"/"off" levels. Inbound log traffic
                // is ONLY this — a peer narrows what it receives, never injects.
                if (f["default"]) logBackend.setDefaultLevel(f["default"]);
                var fl = f.filters || {};
                Object.keys(fl).forEach(function (k) { logBackend.setFilter(k, fl[k]); });
                // Re-assert the mute LAST: an exact key beats it, so a peer
                // asking for our own category by name would otherwise turn the
                // frame echoes back on. The subscription narrows what the device
                // ships; it does not choose what the device publishes.
                muteOwn(logBackend, ownCat);
            }
        });

        ws.closed.connect(function () {
            closed = true;
            conns.forEach(function (c) { c.sig.disconnect(c.fn); });  // stop streaming
            conns = [];
            if (active === ws) active = null;
            // The log subscription belonged to THAT client — the next one gets a
            // clean slate (filters are additive; clearFilters is the only undo).
            // The own-category mute is part of the slate, not of the subscription.
            logBackend.clearFilters();
            muteOwn(logBackend, ownCat);
            log("▼ client gone — waiting for the next");
        });
    });

    var bound = server.listen(host, port);
    if (!bound || bound < 0)
        return fail("listen failed on " + host + ":" + port +
                    " (address unavailable or port in use)");
    // Line the client/test greps for the chosen port (mirrors serve-host.js).
    // Only ever printed on a live listener — see fail() above.
    print("serving " + qmlName + " on " + host + ":" + bound + " — waiting for clients");
}

main();
