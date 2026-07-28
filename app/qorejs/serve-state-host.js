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
// TLS binding, the upgrade auth gate, and the per-peer log-channel wiring are
// identical on both seams — they live in one qrc-embedded module.
var shared = require(':/qorejs/remote-shared.js');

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

// Mute this host's own narration on `backend`. Applied at startup, again after
// every client-supplied `logfilter` (an exact key beats a mute, so a hostile
// peer could otherwise re-enable the ▶/◀ frame echoes and read back the method
// names, args and paths they carry), and again when a client goes away.
var muteOwn = shared.muteOwn;                          // see remote-shared.js

// --- source serving (§10.3) --------------------------------------------------
// A client with no local app.qml asks `{t:"srcget"}` and the device answers with
// the documents themselves. It rides the STATE socket rather than a serveStatic
// route on the same server, because this socket is already open, already
// authenticated (the upgrade gate) and already encrypted — an HTTP route would
// need its own copy of both.
//
// QOREJS_SERVE_SOURCE  = a .qml file, or a directory of them (opt-in: unset
//                        refuses, so a device never ships what it wasn't told to)
// QOREJS_SERVE_SOURCE_ENTRY = entry document when the source is a directory
//                        (default app.qml)
var SRC_MAX_BYTES = 1024 * 1024;      // a UI bundle, not a file server
function readSourceBundle() {
    var src = Sys.getenv("QOREJS_SERVE_SOURCE");
    if (!src) return { error: "source serving not enabled on this device" };

    var info = new QFileInfo(src);
    if (!info.exists()) return { error: "source path does not exist" };

    var dir, names, entry;
    if (info.isDir()) {
        dir = info.absoluteFilePath();
        names = Fs.list(dir, ["*.qml", "*.js", "qmldir"]);
        entry = Sys.getenv("QOREJS_SERVE_SOURCE_ENTRY") || "app.qml";
    } else {
        dir = info.absolutePath();
        names = [info.fileName()];
        entry = info.fileName();
    }

    var files = {}, total = 0, found = false;
    for (var i = 0; i < names.length; i++) {
        var name = String(names[i]);
        var f = new QFile(dir + "/" + name);
        if (!f.open(QIODevice.ReadOnly)) continue;
        var text = String(f.readAll());
        f.close();
        total += text.length;
        if (total > SRC_MAX_BYTES)
            return { error: "source bundle exceeds " + SRC_MAX_BYTES + " bytes" };
        files[name] = text;
        if (name === entry) found = true;
    }
    if (!found) return { error: "entry document '" + entry + "' not found" };
    return { entry: entry, files: files };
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
    // The server must outlive main(): a JS-constructed binding is
    // JavaScriptOwnership, and while GcPin now keeps a LISTENING server alive
    // regardless (lib/qore-core/gc-pin.h), keeping the handle reachable makes
    // that independent of the binding's internals.
    var globals = (function () { return this; })();     // quirk #32: no globalThis
    globals.__deviceServer = server;

    var peers = [];      // live clients (§10.5: multi-client)
    var nextPeerId = 1;

    // This server's OWN print() narration — the ▶/◀ frame echoes above all —
    // is not device state and must never go on the wire (shipping a frame echo
    // makes every frame log a frame; the echoes also carry method names, args
    // and paths a peer has no business reading). Its category is discovered
    // rather than hardcoded — see discoverOwnCategory.
    // The probe closure lives HERE on purpose: the category is inferred from
    // the emitting frame's file (quirk #35), so it must be this file.
    var ownCat = shared.discoverOwnCategory(function () { print(""); });

    // --- peer fan-out -------------------------------------------------------
    // Two rules, both learned the hard way (plans/tui-remote.md §10.5a): a send
    // to a dead peer must never throw into a device NOTIFY handler (an escaping
    // throw wedges V4 signal→JS dispatch for the whole process), and a peer must
    // have exactly ONE exit path, taken at most once — a wrapper can die without
    // ever emitting `closed`, so `closed` alone is not enough to retire one.
    function sendTo(peer, frame) {
        if (peer.closed) return;
        try {
            peer.ws.send(JSON.stringify(frame));
        } catch (e) {
            // Socket wrapper gone (possibly without a `closed` signal). Retire
            // the peer here — the sender is the only place that finds out.
            dropPeer(peer, "send failed: " + String(e && e.message || e));
        }
    }

    // Fan a frame out to every peer except `except` (the originator of a write,
    // suppressed by provenance — wui §9.1a mech 1). Logged ONCE, not per peer.
    function broadcast(frame, except) {
        if (frame.t !== "prop" || !QUIET) log("▶", JSON.stringify(frame));
        // Copy: dropPeer mutates `peers` from inside the loop on a failed send.
        peers.slice().forEach(function (p) {
            if (p !== except) sendTo(p, frame);
        });
    }

    // The single idempotent exit. Reached from `closed`, from a failed send, and
    // from the ws handler's own error path.
    function dropPeer(peer, why) {
        if (peer.closed) return;
        peer.closed = true;
        var i = peers.indexOf(peer);
        if (i >= 0) peers.splice(i, 1);
        // The log subscription belonged to THAT client. addBackend took
        // ownership, so removeBackend is the only way to give it back —
        // otherwise a server accumulates one dead sink per client ever seen.
        if (peer.logBackend) {
            Log.removeBackend(peer.logBackend);
            peer.logBackend = null;
        }
        log("▼ peer", peer.id, "gone (" + why + ") —", peers.length, "left");
    }

    // --- log channel (§6.4) ---
    // The device's log records ride the SAME WebSocket as its state, as a
    // distinct frame type — no second socket, no second port to open on an
    // embedded target. A CallbackBackend is the whole device side: LogCore fans
    // records to it on the main thread (deferred), we frame and send.
    //
    // One backend PER PEER, because the subscription is per-peer: a client
    // narrows what it receives with `logfilter`, and that filter lives in the
    // backend. `peer.sendingLog` (set by shared.attachLogBackend) closes the one
    // loop this creates: a failing ws.send warns, that warning is a record,
    // which would be sent, which would warn… (CallbackBackend has the same guard
    // one level down; both are cheap).
    function attachLogBackend(peer) {
        peer.logBackend = shared.attachLogBackend(
            peer, function (text) { peer.ws.send(text); }, ownCat);
    }

    // --- device -> peers (connected ONCE, for process lifetime) -------------
    // Hoisted out of the connect handler: with N peers, connecting per peer
    // would fire the same NOTIFY N times and leave one connection per client
    // ever seen. The device is a single shared object — one connection, one
    // fan-out.
    var writer = null;   // peer whose inbound `set` is currently being applied

    propNames.forEach(function (n) {
        var sig = notifyOf[n];
        if (!sig || !device[sig] || !device[sig].connect) return;
        device[sig].connect(function () {
            if (!peers.length) return;
            // Provenance suppression: the peer that wrote this value already
            // has it — echoing it back would fight its own local state. Every
            // OTHER peer still needs the update.
            broadcast({ t: "prop", id: OBJECT_ID, name: n, value: device[n] }, writer);
        });
    });

    signals.forEach(function (s) {
        if (!device[s] || !device[s].connect) return;
        device[s].connect(function () {
            if (!peers.length) return;
            var args = Array.prototype.slice.call(arguments);
            broadcast({ t: "sig", id: OBJECT_ID, name: s, args: args });
        });
    });

    log("log channel: shipping device records (muting own category '" + ownCat + "')");

    server.ws('/device', function (ws) {
        // `sendingLog` is the re-entry guard shared.attachLogBackend sets; it is
        // declared here so the peer's shape is readable in one place.
        var peer = { id: nextPeerId++, ws: ws, closed: false, sendingLog: false,
                     logBackend: null };
        peers.push(peer);
        attachLogBackend(peer);
        log("▲ peer", peer.id, "connected from", ws.peerAddress ? ws.peerAddress() : "?",
            "—", peers.length, "now");

        // 0) the interface, before any state: what the client builds its proxy from.
        //    QUIET-able — it is long and unchanging.
        var ifaceFrame = { t: "iface", id: OBJECT_ID, name: exportName,
                           hash: ifaceHash, iface: wireIface };
        if (!QUIET) log("▶", JSON.stringify(ifaceFrame));
        sendTo(peer, ifaceFrame);

        // 1) full dump on connect (§10.6), for THIS peer only — the others
        //    already have the state.
        var dump = {};
        propNames.forEach(function (n) { dump[n] = device[n]; });
        if (!QUIET) log("▶", "dump ->", peer.id);
        sendTo(peer, { t: "dump", id: OBJECT_ID, props: dump });

        // Property streaming (2) and signal relay (3) are NOT per-peer: they are
        // connected once for process lifetime above and fanned out by broadcast().

        // 4) inbound frames
        ws.message.connect(function (text) {
            if (peer.closed) return;
            var f;
            try { f = JSON.parse(text); } catch (e) { return; }
            log("◀", peer.id, text);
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
                sendTo(peer, res);                       // a return goes to its caller
            } else if (f.t === "set") {
                // Validate against the STREAMED set, not every readable property: a
                // property the client never sees is not one it may write.
                if (propNames.indexOf(f.name) < 0) {
                    sendTo(peer, { t: "error", msg: "no property " + f.name }); return;
                }
                if (!writable[f.name]) {
                    sendTo(peer, { t: "error", msg: f.name + " is read-only" }); return;
                }
                // Provenance: name the writer for the duration of the assignment.
                // QML property NOTIFY emits synchronously inside it, so the
                // broadcast that skips this peer (and reaches every other) has
                // already happened by the time the assignment returns — clear
                // inline, not on a 0-timer (that left it set across a tick and
                // could wrongly suppress a device-originated change).
                writer = peer;
                try { device[f.name] = f.value; } finally { writer = null; }
                log("  set", f.name, "=", JSON.stringify(f.value),
                    "(echo suppressed for peer " + peer.id + ")");
            } else if (f.t === "logfilter") {
                // The client narrows its OWN log subscription (§6.4) — the filter
                // lives in that peer's backend, so one peer's choice cannot
                // widen or narrow another's. Same control shape as Qore.LogNet's
                // listen mode: {default, filters} with "dbg"/"inf"/"wrn"/"err"/
                // "off" levels. Inbound log traffic is ONLY this — a peer
                // narrows what it receives, never injects.
                // applyLogFilter re-asserts the mute LAST: an exact key beats it,
                // so a peer asking for our own category by name would otherwise
                // turn the frame echoes back on. The subscription narrows what
                // the device ships; it does not choose what the device publishes.
                shared.applyLogFilter(peer.logBackend, f, ownCat);
            } else if (f.t === "srcget") {
                // Source serving (§10.3): the client has no app.qml and asks the
                // device for one. Opt-in — an unset QOREJS_SERVE_SOURCE refuses,
                // so a device never ships files it wasn't told to.
                var bundle = readSourceBundle();
                if (bundle.error)
                    sendTo(peer, { t: "error", msg: bundle.error });
                else
                    sendTo(peer, { t: "src", entry: bundle.entry, files: bundle.files });
            }
        });

        ws.closed.connect(function () { dropPeer(peer, "closed"); });
    });

    // Auth gate BEFORE the bind: an unauthenticated peer is refused at the
    // upgrade, so it never reaches the device's metaobject at all.
    var gated = shared.installAuth(server, function (why) { log("✋", why); });
    if (Sys.getenv("QOREJS_SERVE_SOURCE") && !gated)
        log("⚠ serving source with no QOREJS_REMOTE_TOKEN — anyone who can reach",
            "the port can read the app documents");

    var listener = shared.listenOn(server, host, port);
    var bound = listener.port;
    if (!bound || bound < 0)
        return fail("listen failed on " + host + ":" + port +
                    " (address unavailable, port in use, or bad cert/key)");
    // Line the client/test greps for the chosen port (mirrors serve-host.js).
    // Only ever printed on a live listener — see fail() above.
    print("serving " + qmlName + " on " + host + ":" + bound +
          " (" + listener.scheme + ") — waiting for clients");
}

main();
