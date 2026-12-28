// The served half of the state seam (plans/009-tui-remote.md §6): one state document,
// many peers. Shared by `--serve-state`, whose peers are WebSockets and BLE links, and
// `--serve-web --shared-state`, whose peers are the browser tabs of the same process.
// Who may connect, and as whom, is the host's business.
//
//   var pub = require(':/qorejs/state-publisher.js').publish(device, "/x/tickets.qml", options);
//   pub.name, pub.iface, pub.hash      what goes into the `iface` frame
//   pub.propNames, pub.stale           streamed properties; those that cannot be
//   pub.peers                          whoever gets what the document sends
//   pub.sendState(peer[, projection])  the frames a peer starts with
//   pub.handle(peer, frame)            a `call` or `set`; false for another frame
//   pub.sendTo(peer, frame), pub.encode(value), pub.dropPeer(peer, why)
//
// A peer is an object of the host with at least { ws, closed: false, role: null }; `ws`
// has send(text) and close(code, reason). The host pushes it to `peers`. Its calls are
// counted there: peer.asked, and peer.answered once the return is sent.
//
// options: log(...)                 what an operator should see
//          echo(...)                every frame; default: nobody wants to know
//          quiet                    no echo of what changes all the time
//          allowed(role, verb, name, kind), denied(peer, verb, name)
//          onDrop(peer, why)        once per peer, when it is gone
//
// For peers that are Sessions of this process, the tabs of `--shared-state` and the
// panes of the demo page (site/): share(), at the end.
//
// No async/await (V4, quirk #2).

// Stream only wire-serializable scalar state. Decide by the DECLARED type: an
// object-valued property (a document's `property var _tick: Timer {}`) would blow up
// JSON.stringify (quirk #26, circular). localInterface() settles it, and leaves out
// everything with a leading `_`, the document-internal convention. For METHODS as much
// as for properties: the method list is an ACL.
var proxy = require(':/qorejs/device-proxy.js');

var OBJECT_ID = 0;              // one instance per host

// The proxy TYPE name. interfaceOf reports the runtime metaobject name of a QML
// document ("QObject_QML_4"), meaningless to a client: the document names itself via
// objectName, else its file does.
function typeName(device, path) {
    if (device.objectName) return device.objectName;
    var stem = new QFileInfo(path).baseName();
    return stem.charAt(0).toUpperCase() + stem.slice(1);
}

function publish(device, path, options) {
    var log = options.log, echo = options.echo || function () {}, quiet = !!options.quiet;
    var allowed = options.allowed || function () { return true; };
    var denied = options.denied || function () {};
    var onDrop = options.onDrop || function () {};

    // The QMetaObject IS the interface AND the ACL (§10.7). What goes on the wire is
    // the exposed projection, not the raw walk: the client generates its proxy from
    // exactly this, so it declares exactly the members that are streamed and accepted.
    var iface = proxy.localInterface(repl.interfaceOf(device), device);
    var name = typeName(device, path);
    var propNames = iface.properties.map(function (p) { return p.name; });
    var signals = iface.signals.map(function (s) { return s.name; });
    // Null prototypes: these are asked for names a peer sent, and "toString" is
    // a member of every plain object.
    var writable = Object.create(null), notifyOf = Object.create(null), methods = Object.create(null);
    iface.properties.forEach(function (p) {
        if (p.writable) writable[p.name] = true;
        if (p.notify) notifyOf[p.name] = p.notify;
    });
    iface.methods.forEach(function (m) { methods[m.name] = true; });

    // §10.14 version guard: the client remembers this hash and refuses to keep running
    // against a document whose interface changed under it. Deterministic: interfaceOf
    // emits declaration order, so JSON.stringify is stable.
    var hash = QCryptographicHash.hashHex(JSON.stringify(iface), QCryptographicHash.Sha256);

    var peers = [];             // live clients (§10.5: multi-client)

    // --- peer fan-out -------------------------------------------------------
    // Two rules, both learned the hard way (plans/009-tui-remote.md §10.5a): a send
    // to a dead peer must never throw into a device NOTIFY handler (an escaping
    // throw wedges V4 signal→JS dispatch for the whole process), and a peer must
    // have exactly ONE exit path, taken at most once — a wrapper can die without
    // ever emitting `closed`, so `closed` alone is not enough to retire one.
    // A third: a value the document hands over may have no JSON form (a QObject, a
    // circular `var`). That is the value's problem, not the peer's: the frame is
    // left out, and a caller waiting for it gets an error.
    function encode(v) {
        try { return JSON.stringify(v); } catch (e) { return null; }
    }
    function sendTo(peer, frame) {
        var text = encode(frame);
        if (text === null && frame.t === "ret")
            text = encode({ t: "ret", rid: frame.rid, value: null,
                            error: "the return value has no JSON form" });
        if (text === null) return notSent(frame);
        sendText(peer, text);
    }
    function notSent(frame) {
        log("⚠ not sent:", frame.t, frame.name || "", "— its value has no JSON form");
    }
    function sendText(peer, text) {
        if (peer.closed) return;
        try {
            peer.ws.send(text);
        } catch (e) {
            // Socket wrapper gone (possibly without a `closed` signal). Retire
            // the peer here — the sender is the only place that finds out. Close
            // too: a peer still on the line must not go on believing it is served.
            dropPeer(peer, "send failed: " + String(e && e.message || e));
            try { peer.ws.close(1011, "send failed"); } catch (x) {}
        }
    }

    // Fan a frame out to every peer except `except` (the peer that wrote this very
    // property, suppressed by provenance — wui §9.1a mech 1), and skipping any peer
    // whose role may not receive it (021-remote-authz.md §4.2). Echoed ONCE, not per peer.
    function broadcast(frame, except, verb, kind) {
        var text = encode(frame);
        if (text === null) return notSent(frame);
        if (frame.t !== "prop" || !quiet) echo("▶", text);
        // Copy: dropPeer mutates `peers` from inside the loop on a failed send.
        peers.slice().forEach(function (p) {
            if (p === except) return;
            if (verb && !allowed(p.role, verb, frame.name, kind)) return;
            sendText(p, text);
        });
    }

    // The single idempotent exit. Reached from `closed`, from a failed send, and
    // from the host's own error paths.
    function dropPeer(peer, why) {
        if (peer.closed) return;
        peer.closed = true;
        var i = peers.indexOf(peer);
        if (i >= 0) peers.splice(i, 1);
        onDrop(peer, why);
    }

    // --- document -> peers (connected ONCE, for process lifetime) -----------
    // With N peers, connecting per peer would fire the same NOTIFY N times and leave
    // one connection per client ever seen. The document is a single shared object —
    // one connection, one fan-out.
    var writing = null;  // {peer, name} of the inbound `set` being applied

    propNames.forEach(function (n) {
        var sig = notifyOf[n];
        if (!sig || !device[sig] || !device[sig].connect) return;
        device[sig].connect(function () {
            if (!peers.length) return;
            // Provenance suppression: the peer that wrote THIS property already
            // has the value — echoing it back would fight its own local state.
            // Every other peer needs the update, and so does the writer for any
            // other property its write changed (a binding, a handler).
            broadcast({ t: "prop", id: OBJECT_ID, name: n, value: device[n] },
                      writing && writing.name === n ? writing.peer : null, "r", "property");
        });
    });

    signals.forEach(function (s) {
        if (!device[s] || !device[s].connect) return;
        device[s].connect(function () {
            if (!peers.length) return;
            var args = Array.prototype.slice.call(arguments);
            broadcast({ t: "sig", id: OBJECT_ID, name: s, args: args },
                      null, "s", "signal");
        });
    });

    // The interface and a dump of its properties: all of them, or what the host lets
    // this peer see, { iface, hash, propNames }.
    function sendState(peer, projection) {
        var proj = projection || { iface: iface, hash: hash, propNames: propNames };
        var frame = { t: "iface", id: OBJECT_ID, name: name, hash: proj.hash, iface: proj.iface };
        if (!quiet) echo("▶", JSON.stringify(frame));
        sendTo(peer, frame);
        var dump = {};
        proj.propNames.forEach(function (n) {
            // One value without a JSON form must not cost the peer all the others.
            if (encode(device[n]) !== null) dump[n] = device[n];
            else log("⚠ property", n, "left out of the dump: its value has no JSON form");
        });
        if (!quiet) echo("▶", "dump ->", peer.id);
        sendTo(peer, { t: "dump", id: OBJECT_ID, props: dump });
    }

    // --- peer -> document ----------------------------------------------------
    function call(peer, f) {
        peer.asked = (peer.asked || 0) + 1;
        function reply(value, error) {      // a return goes to its caller
            peer.answered = (peer.answered || 0) + 1;
            sendTo(peer, { t: "ret", rid: f.rid, value: value, error: error });
        }
        function failed(e) { reply(null, String(e && e.message || e) || "failed"); }
        try {
            // The declared method set is the ACL floor (`_`/non-method); allowed()
            // narrows it per role. A denied method is HIDDEN ("no method") — its
            // existence is not disclosed to this peer.
            if (typeof f.method !== "string" || !methods[f.method] || !allowed(peer.role, "x", f.method, "method"))
                throw new Error("no method " + f.method);
            var fn = device[f.method];
            if (typeof fn !== "function") throw new Error("no method " + f.method);
            var value = fn.apply(device, f.args || []);
            // An answer that takes time (a Worker, a request): the caller gets what
            // the Promise comes to, as it does with the document in its own engine.
            if (value && typeof value === "object" && typeof value.then === "function")
                value.then(function (v) { reply(v, ""); }, failed);
            else reply(value, "");
        } catch (e) { failed(e); }
    }

    function set(peer, f) {
        // Hidden if not streamed or read-denied ("no property"); read-only
        // if meta non-writable; FORBIDDEN if meta-writable but role-write-
        // denied (existence is already disclosed by the projection, §5).
        if (propNames.indexOf(f.name) < 0 || !allowed(peer.role, "r", f.name, "property"))
            return sendTo(peer, { t: "error", msg: "no property " + f.name });
        if (!writable[f.name])
            return sendTo(peer, { t: "error", msg: f.name + " is read-only" });
        if (!allowed(peer.role, "w", f.name, "property")) {
            denied(peer, "w", f.name);
            sendTo(peer, { t: "error", code: "forbidden", name: f.name, msg: "forbidden: " + f.name });
            return settleWrite(peer, f);
        }
        // Provenance: name the writer for the duration of the assignment. QML
        // property NOTIFY emits synchronously inside it, so the broadcast that skips
        // this peer (and reaches every other) has already happened by the time the
        // assignment returns — clear inline, not on a 0-timer (that left it set
        // across a tick and could wrongly suppress a document-originated change).
        writing = { peer: peer, name: f.name };
        try {
            device[f.name] = f.value;
            echo("  set", f.name, "=", JSON.stringify(f.value));
        } catch (e) {                    // a value of the wrong type
            echo("  set", f.name, "refused:", String(e && e.message || e));
            sendTo(peer, { t: "error", code: "invalid", name: f.name,
                           msg: f.name + ": " + String(e && e.message || e) });
        } finally { writing = null; }
        settleWrite(peer, f);
    }

    // The end of a `set`. A client shows its own write at once and gets no echo
    // of it, so it has to be told when the document holds something else: a value
    // that was clamped, rounded to the property's type, or refused.
    function settleWrite(peer, f) {
        var now = device[f.name], same = now === f.value;
        try { same = same || JSON.stringify(now) === JSON.stringify(f.value); } catch (e) {}
        if (!same) sendTo(peer, { t: "prop", id: OBJECT_ID, name: f.name, value: now });
    }

    return {
        name: name, iface: iface, hash: hash, propNames: propNames, peers: peers,
        // §7: a non-CONSTANT property with no NOTIFY cannot stream — the client would
        // hold the connect-time value forever.
        stale: iface.properties.filter(function (p) { return !p.notify && !p.constant; })
                               .map(function (p) { return p.name; }),
        encode: encode, sendTo: sendTo, sendState: sendState, dropPeer: dropPeer,
        handle: function (peer, f) {
            if (f.t === "call") call(peer, f);
            else if (f.t === "set") set(peer, f);
            else return false;
            return true;
        }
    };
}

// One instance of a document for several Sessions of this process: a database, exclusive
// hardware (plans/033-wui-web-app.md §5.2). It lives in this engine. A Session has the
// module that --remote-state generates, and a LocalLink where that has a WebSocket.
//
//   var state = share("file:///x/tickets.qml", "tickets.qml", { log: log });
//   state.error                    why there is none; then there is nothing else
//   state.root                     the import path that has the module `State`
//   state.document, state.published
//   var peer = state.join(session);    before session.load(): the module resolves when
//                                      the document is compiled
//   state.leave(peer);                 when the session is gone, or did not load
//
// `name` is for messages, and the type is called after it. options.mount: instead of
// __qoreMountFiles. Nothing is copied, so the document may import files beside it.
function share(url, name, options) {
    var comp = Qt.createComponent(url);
    if (comp.status === 3 /* Error */)
        return { error: "could not load " + name + ": " + comp.errorString() };
    var doc = comp.createObject(null);
    if (!doc) return { error: "cannot instantiate " + name + ": " + comp.errorString() };
    var pub = publish(doc, name, { log: options.log });
    if (pub.stale.length)
        options.log("⚠ " + name + ": tabs will not see these change, they have no NOTIFY:", pub.stale.join(", "));
    var hidden = repl.interfaceOf(doc).properties.map(function (p) { return p.name; }).filter(function (n) {
        return n.charAt(0) !== "_" && pub.propNames.indexOf(n) < 0;
    });
    if (hidden.length)
        options.log("⚠ " + name + ": tabs do not have these, only a number, a text or a bool is passed on:",
                    hidden.join(", ") + ". A method can return them; with a leading _ they are meant to be private");
    var root;
    try {
        var source = proxy.generateType(pub.name, pub.iface, 0);
        root = (options.mount || __qoreMountFiles)(proxy.moduleFiles([{ name: pub.name, source: source }]));
    } catch (e) {
        return { error: "cannot generate the State module: " + e.message };
    }

    var joined = 0;
    return {
        root: root, document: doc, published: pub,
        join: function (session) {
            session.addImportPath(root);
            var link = __qoreLocalLink();
            var peer = { id: ++joined, ws: link, closed: false, role: null, asked: 0, answered: 0 };
            link.opened.connect(function () {
                pub.peers.push(peer);
                pub.sendState(peer);
            });
            link.message.connect(function (text) { pub.handle(peer, JSON.parse(text)); });
            session.setGlobal("__qoreStateLink", link.farEnd());
            return peer;
        },
        leave: function (peer) {
            pub.dropPeer(peer, "gone");
            peer.ws.close();
        }
    };
}

module.exports = { publish: publish, share: share, typeName: typeName };
