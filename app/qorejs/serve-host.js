// The `--serve` host: every client that connects gets a Session with its own instance of the
// document, whose Screen has the socket for a terminal (`ttyDevice`). Started by runServe() in
// remote-mode.cpp. How to use it: docs/tui/14-remote.md.
//
// On ws:// (the default) binary messages are the bytes of the terminal, text messages a control
// channel: hello, welcome, log records. tcp:// has only the bytes, so no authorization and no TLS;
// a plain telnet client may come there too.
//
// All sessions share one event loop: while one works synchronously the others wait.

var shared = require(':/qorejs/remote-shared.js');

// exit() is deferred (quirk #7) and the script goes on: nothing is bound unless all checks passed.
var startupOk = true;
function fail(msg) { print(msg); exit(1); startupOk = false; }

var qmlName = argv[1] || "";
if (!qmlName) fail("usage: qorejs --serve <app.qml> [[ws://|tcp://]host:port]");
var bind = argv[2] || "0.0.0.0:4242";
var scheme = "ws";
var m = /^(ws|wss|tcp):\/\/(.*)$/.exec(bind);
if (m) { scheme = m[1]; bind = m[2]; }
var addr = shared.parseBind(bind);
if (!addr) fail("invalid host:port '" + bind + "'");
var host = addr ? addr.host : "";
var port = addr ? addr.port : 0;
if (scheme === "wss" && !(Sys.getenv("QOREJS_TLS_CERT") && Sys.getenv("QOREJS_TLS_KEY")))
    fail("wss:// needs QOREJS_TLS_CERT and QOREJS_TLS_KEY");

// --- per-peer authorization (plans/021-remote-authz.md §6) ---
var authz = shared.loadPrincipals(function (w) { print("✋ " + w); });
if (authz.error) fail("config error: " + authz.error);
var authzConfigured = authz.configured;
var principals = authz.byToken;

// tcp:// has no upgrade gate and no hello: who has set a credential wants it asked for.
if (scheme === "tcp") {
    if (authzConfigured)
        fail("authz (QOREJS_REMOTE_TOKENS/_ACL) needs ws or wss — tcp:// has no identity channel");
    else if (Sys.getenv("QOREJS_REMOTE_TOKEN"))
        fail("QOREJS_REMOTE_TOKEN needs ws or wss — tcp:// cannot ask a client for it");
}

// Principal -> document: QOREJS_SERVE_DOCS ('principal:path,...'), and over it `doc` in
// QOREJS_REMOTE_ACL. Without an entry: the document of the command line.
var docsByPrincipal = (function () {
    var map = Object.create(null);
    var envList = Sys.getenv("QOREJS_SERVE_DOCS") || "";
    if (envList.length) {
        envList.split(",").forEach(function (pair) {
            pair = pair.trim();
            if (!pair) return;
            var c = pair.indexOf(":");
            if (c <= 0) {
                print("✋ QOREJS_SERVE_DOCS: malformed '" + pair + "' (want principal:path) — ignored");
                return;
            }
            map[pair.slice(0, c)] = pair.slice(c + 1);
        });
    }
    for (var cred in principals) {            // JSON `doc` is authoritative
        var e = principals[cred];
        if (e && e.doc) map[e.principal] = e.doc;
    }
    return map;
})();
function resolveDoc(principal) {
    if (principal && Object.prototype.hasOwnProperty.call(docsByPrincipal, principal))
        return docsByPrincipal[principal];
    return qmlName;
}

// A component belongs to one engine, so every session compiles its document again. All are tried at
// the start: a mistake in the one of some principal would show only when that one connects.
if (startupOk) probeDocuments();
function probeDocuments() {
    var probe = new Session();
    if (!probe.valid) return fail("cannot start: " + probe.errorString);
    var seen = Object.create(null);
    var docs = [qmlName];
    for (var p in docsByPrincipal) docs.push(docsByPrincipal[p]);
    for (var i = 0; i < docs.length; i++) {
        var name = docs[i];
        if (seen[name]) continue;
        seen[name] = true;
        if (!probe.compile(shared.docUrl(name)))   // compile only: instantiating would seize the tty
            return fail("could not load " + name + " : " + probe.errorString);
    }
    probe.destroy();
}

var MAX_PENDING = shared.maxPending();

var live = [];        // live {session, close} — a Session is GC-owned, so the
                      // host MUST hold a reference to every one of them
var livePeers = [];   // peer records (ws only) — for the pending cap + cleanup
var peerSeq = 0;      // names sessions "s1", "s2", … in the log dispatch plane

// Records name the session they come from. Also without the log channel: a LogView in a served
// document shows only its own (Log.origin).
Log.trackOrigins(true);

function teardown(s, why) {
    var idx = -1;
    for (var i = 0; i < live.length; i++) if (live[i].session === s) { idx = i; break; }
    if (idx < 0) return;                        // already torn down (done + closed both fired)
    var entry = live[idx];
    live.splice(idx, 1);
    s.destroy();                               // ~StreamTty drops the transport
    // A WebSocket outlives the device made from it, a TCP socket does not.
    if (entry.close) entry.close();
    print("session ended (" + why + ") — waiting for the next client");
}

// A session for one peer, with `device` (any QIODevice) as its terminal. `peer` is null on tcp.
// Returns null if it was refused; the caller closes the transport.
function servePeer(device, peer, refuse, closeTransport) {
    var docName = resolveDoc(peer ? peer.principal : null);
    var docUrl = shared.docUrl(docName);
    var s = new Session();
    if (!s.valid) {                             // live-engine cap (QOREJS_MAX_SESSIONS)
        print("refusing connection: " + s.errorString);
        refuse("busy: " + s.errorString);
        return null;
    }
    // Before load(), for what a document logs while it is created. Always, see trackOrigins() above.
    s.origin = "s" + (++peerSeq);
    // Initial properties: a Screen takes its terminal while it is created, and a document may look
    // at `principal` then. If it does not declare that one, Qt warns, no more.
    var props = { ttyDevice: device };
    // From the event loop: it may quit while it loads, when it is not in `live` yet.
    s.quitRequested.connect(function (code) {
        setTimeout(function () { teardown(s, code ? "Qt.exit(" + code + ")" : "Qt.quit()"); }, 0);
    });
    // Telnet is a matter of raw TCP. Left to guess, the Screen would take a ws
    // client on a slow link for one, before its handshake is here.
    if (peer) props.ttyProtocol = "stream";
    if (peer && authzConfigured && peer.principal) props.principal = peer.principal;
    if (!s.load(docUrl, props)) {
        print("could not load", docName, ":", s.errorString);
        s.destroy();
        refuse("load failed: " + s.errorString);
        return null;
    }
    if (peer) peer.session = s;
    live.push({ session: s, close: closeTransport || null });

    // It ends by its own `done`, by Qt.quit() (above), or when the client goes.
    var hasDone = s.on("done", function () { teardown(s, "quit"); });
    s.on("closed", function () { teardown(s, "client gone"); });

    // Ctrl+C does not end the host, so without `done` it has to end the session.
    if (!hasDone)
        s.on("interrupted", function () { teardown(s, "interrupted"); });
    return s;
}

function announce(actualPort) {
    // Tests take the port from "on <host>:<port>".
    print("serving " + qmlName + " on " + shared.urlHost(host) + ":" + actualPort +
          " (" + scheme + ") — waiting for clients");
    shared.announceMdns("screen", host, actualPort, scheme, function (m) { print(m); });
}

var server = null;    // held (plans/009-tui-remote.md §10.5a: a GC'd server closes
                      // its listener and deletes live socket wrappers)

if (!startupOk) {
    // fail() already reported and requested exit(1); bind nothing.
} else if (scheme === "tcp") {
    var { QTcpServer } = require('qore:network');
    server = new QTcpServer();
    if (!server.listen(host, port)) {
        // QTcpServer::errorString() isn't exposed on the JS wrapper; report the bind.
        fail("listen failed on " + shared.urlHost(host) + ":" + port +
             " (address unavailable or port in use)");
    } else {
        announce(server.serverPort());
    }

    server.newConnection.connect(function () {
        var sock = server.nextPendingConnection();
        // No principal, no log. The first byte tells telnet from a qorejs client.
        servePeer(sock, null, function () { sock.close(); });
    });
} else {
    // The session gets only the binary messages, as a QIODevice. Text messages stay here.
    var { HttpServer } = require('qore:httpserver');
    server = new HttpServer();
    shared.limitServer(server);

    // Off unless asked for: the log is one for the whole process. A peer gets the records of its own
    // session, within its grant.
    var logOn = Sys.getenv("QOREJS_SERVE_LOG") === "1";
    var ownCat = logOn ? shared.discoverOwnCategory(function () { print(""); }) : "";

    function sendTo(ws, peer, frame) {
        if (peer.closed) return;
        try { ws.send(JSON.stringify(frame)); } catch (e) {}
    }

    // The only exit of a ws peer. addBackend() took ownership: nothing else frees the backend.
    function dropPeer(ws, peer, why) {
        if (peer.closed) return;
        peer.closed = true;
        if (peer.helloTimer) { clearTimeout(peer.helloTimer); peer.helloTimer = null; }
        if (peer.logBackend) { Log.removeBackend(peer.logBackend); peer.logBackend = null; }
        var idx = livePeers.indexOf(peer);
        if (idx >= 0) livePeers.splice(idx, 1);
        if (peer.session) teardown(peer.session, why);
    }

    // Has to run while the hello is handled, not a turn later: binary messages are received from the
    // first ws.device() on, and the peer sends the size of its terminal right behind the hello.
    function serveNow(ws, peer, grant) {
        var s = servePeer(ws.device(), peer,
            function (why) { sendTo(ws, peer, { t: "error", msg: why });
                             try { ws.close(1013, "busy"); } catch (e) {} },
            function () { try { ws.close(1000, "session ended"); } catch (e) {} });
        if (s && logOn) {
            peer.logBackend = shared.attachLogBackend(
                peer, function (text) { ws.send(text); }, ownCat, grant);
            peer.logBackend.setOriginFilter(s.origin);
        }
        return s;
    }

    function handleHello(ws, peer, f) {
        if (!authzConfigured) return;          // non-authz host: ignore, already served
        if (peer.role !== undefined) return;   // already authenticated; ignore re-hello
        var entry = shared.lookupPrincipal(principals, f.token);
        if (!entry) {
            print("✋ deny hello", f.token ? "(bad token)" : "(no token)");
            sendTo(ws, peer, { t: "error", code: "unauthorized", msg: "unauthorized" });
            try { ws.close(4001, "unauthorized"); } catch (e) {}
            dropPeer(ws, peer, "unauthorized");
            return;
        }
        if (peer.helloTimer) { clearTimeout(peer.helloTimer); peer.helloTimer = null; }
        peer.principal = entry.principal;
        peer.role = entry.role;
        peer.logGrant = entry.logGrant;        // [] ⇒ none; null ⇒ unrestricted ("@")
        print("● auth as", peer.principal, "(role " + peer.role + ")");
        sendTo(ws, peer, { t: "welcome", principal: peer.principal, role: peer.role });
        serveNow(ws, peer, peer.logGrant);
    }

    server.ws('/screen', function (ws) {
        // role null: no authorization configured; undefined: no hello yet, nothing is served.
        var peer = { closed: false, sendingLog: false, logBackend: null,
                     principal: null, role: authzConfigured ? undefined : null,
                     logGrant: null, helloTimer: null, session: null };
        livePeers.push(peer);

        // Text messages only: hello and logfilter.
        ws.message.connect(function (text) {
            if (peer.closed) return;
            var f;
            try { f = JSON.parse(text); } catch (e) { return; }
            if (!f) return;
            if (f.t === "hello") { handleHello(ws, peer, f); return; }
            if (authzConfigured && peer.role === undefined) {
                sendTo(ws, peer, { t: "error", code: "unauthorized", msg: "hello required" });
                return;
            }
            if (f.t === "logfilter" && peer.logBackend) {
                shared.applyLogFilter(peer.logBackend, f, ownCat,
                                      authzConfigured ? peer.logGrant : null);
            }
        });

        ws.closed.connect(function () { dropPeer(ws, peer, "client gone"); });

        if (authzConfigured) {
            var pending = 0;
            livePeers.forEach(function (p) { if (p.role === undefined) pending++; });
            if (pending > MAX_PENDING) {
                print("✋ refused —", MAX_PENDING, "unidentified peers already");
                sendTo(ws, peer, { t: "error", code: "busy",
                                   msg: "too many pending peers" });
                try { ws.close(4001, "busy"); } catch (e) {}
                dropPeer(ws, peer, "pending cap");
                return;
            }
            // Until its hello a peer gets nothing.
            peer.helloTimer = setTimeout(function () {
                print("✋ dropped — no hello within 5s");
                try { ws.close(4001, "hello timeout"); } catch (e) {}
                dropPeer(ws, peer, "hello timeout");
            }, 5000);
        } else {
            serveNow(ws, peer, null);
        }
    });

    shared.installAuth(server, function (why) { print("✋ " + why); });

    var listener = shared.listenOn(server, host, port);
    if (!listener.port) {
        fail(listener.error || "listen failed on " + shared.urlHost(host) + ":" + port +
             " (address unavailable, port in use, or bad cert/key)");
    } else {
        scheme = listener.scheme;
        announce(listener.port);
    }
}
