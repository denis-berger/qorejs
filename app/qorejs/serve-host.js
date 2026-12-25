// qorejs `--serve` host — embedded (qrc:/qorejs/serve-host.js), driven by
// runServe() in remote-mode.cpp. Serves any Screen-rooted .qml over TCP: each
// client that connects gets its own `Session` — an isolated QQmlEngine on this
// same thread and tracker — holding its own Screen, whose transport is the
// socket (StreamTty, via the ttyDevice property). The host stays up across
// sessions; a client disconnect tears that session down and waits for the next.
//
// Isolation is per connection: two clients do NOT share globals, the require
// cache, or singletons (plans/011-tui-terminal-abstraction.md §7.3). The cost, as
// designed: all sessions share one event loop, so one session's SYNCHRONOUS
// work (e.g. a Sql query) stalls the others — push heavy work to a Worker.
//
// This is the generalized, non-interactive core of examples/remote-screen.js
// (the self-contained loopback client half is dropped — a real client connects
// from another process; see examples/tui/remote-screen-client.qml, or the
// built-in `qorejs --remote-ui host:port`).
//
// TWO transports, one seam. The address may carry a scheme:
//
//   0.0.0.0:4242        -> ws   (default) — a Qore.HttpServer WebSocket at
//                                /screen: binary message = tty bytes, text
//                                message = JSON control (the log channel, and
//                                the hello/welcome identity handshake under
//                                per-peer authorization).
//   ws://0.0.0.0:4242   -> ws   (explicit)
//   tcp://0.0.0.0:4242  -> raw TCP — the lean original path: one byte stream,
//                                no control channel, no TLS, no auth. Refused
//                                when per-peer authorization is configured
//                                (tcp cannot carry a hello). A STOCK telnet
//                                client may connect here too: the Screen's
//                                AutoTty tells it from a qorejs peer by the
//                                first byte (IAC) or by its silence.
//
// StreamTty is transport-blind (it wraps any QIODevice), so the §7.1 framing
// (0x01 keys / 0x02 resize / 0x03 handshake) is IDENTICAL on both — on ws it
// simply travels inside binary messages. Nothing in lib/tui changes.
//
// Per-peer authorization (plans/021-remote-authz.md §6) is ws/wss only: the screen
// seam has no metaobject to gate, so identity arrives as a `hello` TEXT frame,
// resolves to a principal, and reaches the session as an initial `principal`
// property (a document branches on it) — plus an optional principal→document
// map. It layers ON TOP of the upgrade gate (installAuth): admission answers
// "may this peer open a socket"; identity answers "who is it and what may it
// touch". With no principal config the identity layer is off and today's
// behavior holds.
//
// argv (set by runServe): argv[1] = target .qml, argv[2] = optional [scheme://]host:port
// (default 0.0.0.0:4242). No async/await (V4, quirk #2) — plain callbacks.

var shared = require(':/qorejs/remote-shared.js');

// --- args ---
var qmlName = argv[1] || "";
if (!qmlName) {
    print("usage: qorejs --serve <app.qml> [[ws://|tcp://]host:port]");
    exit(1);
}
var bind = argv[2] || "0.0.0.0:4242";
var scheme = "ws";
var m = /^(ws|wss|tcp):\/\/(.*)$/.exec(bind);
if (m) { scheme = m[1]; bind = m[2]; }
var colon = bind.lastIndexOf(":");
var host = (colon >= 0) ? bind.slice(0, colon) : "0.0.0.0";
var port = parseInt((colon >= 0) ? bind.slice(colon + 1) : bind, 10);
if (isNaN(port) || port < 0 || port > 65535) {   // 0 = ephemeral (valid)
    print("invalid host:port '" + bind + "'");
    exit(1);
}

// Resolve a served .qml to a file:// URL (absolute as-is, else against CWD).
function qmlUrl(name) {
    var abs = (name.charAt(0) === "/") ? name : new QDir(name).absolutePath();
    return "file://" + abs;
}

// --- per-peer authorization (§6) -------------------------------------------
var authz = shared.loadPrincipals(function (w) { print("✋ " + w); });
if (authz.error) { print("config error: " + authz.error); exit(1); }
var authzConfigured = authz.configured;
var principals = authz.byToken;

// tcp:// bypasses HttpServer entirely (raw QTcpServer), so it can carry neither
// the hello identity frame nor the upgrade gate. Fail closed: an operator who
// configured principals clearly wants identity; tcp cannot provide it.
if (authzConfigured && scheme === "tcp") {
    print("authz (QOREJS_REMOTE_TOKENS/_ACL) needs ws or wss — tcp:// has no identity channel");
    exit(1);
}

// Principal → served .qml map (§6 knob 2). Two sources, JSON wins (matching the
// token-table precedence): QOREJS_SERVE_DOCS env ('principal:path,...') first,
// then a `doc` field on each QOREJS_REMOTE_ACL JSON entry (loadPrincipals passes
// it through). A principal with no entry falls back to the argv document.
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

// A QQmlComponent is engine-bound, so it cannot be built once and reused across
// session engines; each session compiles the document itself. Fail fast anyway —
// a throwaway session tells us at startup whether the documents even load. EVERY
// servable document is probed, not just argv's: a typo in a mapped path would
// otherwise surface only when that principal connects, as a load failure the
// peer sees as a "busy" close.
// exit() is DEFERRED (quirk #7), so the rest of this script still runs after a
// failure; the result gates the listen() below so a misconfigured host never
// binds a port (it would otherwise accept peers for the documents that DID
// compile, in the window before the loop starts and the exit lands).
var startupOk = (function () {
    var probe = new Session();
    if (!probe.valid) {
        print("cannot start:", probe.errorString);
        exit(1);
        return false;
    }
    var seen = Object.create(null);
    var docs = [qmlName];
    for (var p in docsByPrincipal) docs.push(docsByPrincipal[p]);
    for (var i = 0; i < docs.length; i++) {
        var name = docs[i];
        if (seen[name]) continue;
        seen[name] = true;
        if (!probe.compile(qmlUrl(name))) {   // compile only: instantiating would seize the tty
            print("could not load", name, ":", probe.errorString);
            exit(1);
            return false;
        }
    }
    probe.destroy();
    return true;
})();

// Cap on sockets that have connected but not yet sent hello. Each holds a socket
// and a 5 s timer; with QOREJS_REMOTE_TOKENS as the ONLY knob there is no
// upgrade gate in front, so anyone who can reach the port could otherwise hold
// unbounded sockets open and guess tokens through them. Bounding is NOT rate
// limiting (§7, deferred); it keeps the un-gated window finite.
var MAX_PENDING = (function () {
    var n = parseInt(Sys.getenv("QOREJS_MAX_PENDING") || "8", 10);
    return (isNaN(n) || n < 0) ? 8 : n;
})();

var live = [];        // live {session, close} — a Session is GC-owned, so the
                      // host MUST hold a reference to every one of them
var livePeers = [];   // peer records (ws only) — for the pending cap + cleanup
var peerSeq = 0;      // names sessions "s1", "s2", … in the log dispatch plane

// This host is multi-engine by construction (one Session per client) over one
// process-global LogCore, so records must carry the session that emitted them.
// Unconditional, not gated on the wire log channel: the on-screen consumer — a
// LogView inside the served document, which is the only place a log pane CAN
// live on this seam — scopes itself off Log.origin, and it must be scoped
// whether or not anyone subscribed over the socket. Cost is a qApp event filter
// for the process; a --serve host is exactly the case it exists for.
Log.trackOrigins(true);

// End one served session; the host stays up for the next client.
function teardown(s, why) {
    var idx = -1;
    for (var i = 0; i < live.length; i++) if (live[i].session === s) { idx = i; break; }
    if (idx < 0) return;                        // already torn down (done + closed both fired)
    var entry = live[idx];
    live.splice(idx, 1);
    s.destroy();                               // ~StreamTty drops the transport
    // On raw TCP, destroying the StreamTty deletes the socket and the client
    // sees a disconnect. A WebSocket outlives its QIODevice view, so the ws
    // transport has to be closed explicitly — otherwise the peer hangs.
    if (entry.close) entry.close();
    print("session ended (" + why + ") — waiting for the next client");
}

// Give one connected peer its own engine, with `device` (any QIODevice) as that
// session's Screen transport. Transport-agnostic: a raw QTcpSocket and a
// WebSocketDevice are the same thing from here. `peer` is the ws peer record
// (may be null on the tcp path) so the principal initial property + the session
// back-reference can be wired. Returns the Session, or null if it was refused
// (the caller closes its own transport).
function servePeer(device, peer, refuse, closeTransport) {
    var docName = resolveDoc(peer ? peer.principal : null);
    var docUrl = qmlUrl(docName);
    var s = new Session();
    if (!s.valid) {                             // live-engine cap (QOREJS_MAX_SESSIONS)
        print("refusing connection: " + s.errorString);
        refuse("busy: " + s.errorString);
        return null;
    }
    // Name the session in the log dispatch plane BEFORE load(), so the records a
    // document emits while being constructed are attributed too. ALWAYS, not
    // only when the wire log channel is on: a served document may hold its own
    // LogView, and that pane reads `Log.origin` to scope itself to its own
    // client. Tying this to QOREJS_SERVE_LOG made every pane show every tenant.
    s.origin = "s" + (++peerSeq);
    // ttyDevice must be an INITIAL property: the Screen swaps in the tty
    // wrapper during componentComplete, so a later set would be too late.
    // `principal` (§6) reaches the document the same way — BEFORE
    // componentComplete — so a served document can branch on it during
    // creation. Only authz-served docs receive it; a doc that does not declare
    // `property string principal` gets a harmless Qt warning, docs that branch
    // declare it.
    var props = { ttyDevice: device };
    if (peer && authzConfigured && peer.principal) props.principal = peer.principal;
    if (!s.load(docUrl, props)) {
        print("could not load", docName, ":", s.errorString);
        s.destroy();
        refuse("load failed: " + s.errorString);
        return null;
    }
    if (peer) peer.session = s;
    live.push({ session: s, close: closeTransport || null });

    // A `done`-emitting payload (e.g. 'q') ends the session; a client disconnect
    // (closed) ends it from the other direction. A payload that calls Qt.quit()
    // ends the whole host directly. Signals cross the engine seam through on().
    var hasDone = s.on("done", function () { teardown(s, "quit"); });
    s.on("closed", function () { teardown(s, "client gone"); });

    // A served Screen's Ctrl-C no longer ends the process (it does not own the
    // controlling terminal — one client must not kill the server), so a document
    // that declares no `done` would otherwise be unquittable: fall back to the
    // Screen's own `interrupted` signal for exactly that case.
    if (!hasDone)
        s.on("interrupted", function () { teardown(s, "interrupted"); });
    return s;
}

function announce(actualPort) {
    // The "on <host>:<port>" substring is the harness's port hook — keep it.
    print("serving " + qmlName + " on " + host + ":" + actualPort +
          " (" + scheme + ") — waiting for clients");
    shared.announceMdns("screen", host, actualPort, scheme, function (m) { print(m); });
}

var server = null;    // held for process lifetime (§10.5a: a GC'd server closes
                      // its listener and deletes live socket wrappers)

if (!startupOk) {
    // A startup failure already printed and requested exit(1); bind nothing.
} else if (scheme === "tcp") {
    var { QTcpServer } = require('qore:network');
    server = new QTcpServer();
    if (!server.listen(host, port)) {
        // QTcpServer::errorString() isn't exposed on the JS wrapper; report the bind.
        print("listen failed on " + host + ":" + port +
              " (address unavailable or port in use)");
        exit(1);
    }
    announce(server.serverPort());

    server.newConnection.connect(function () {
        var sock = server.nextPendingConnection();
        // tcp is non-authz by construction (refused at startup if authz is
        // configured), so no peer record, no principal, no log channel. The
        // ttyProtocol is the default "auto": the FIRST inbound byte tells a
        // stock telnet client (IAC) from a qorejs stream peer, so one port
        // serves both — the Screen's AutoTty decides where bytes are consumed.
        servePeer(sock, null, function () { sock.close(); });
    });
} else {
    // ws / wss — one HttpServer, one endpoint. The host keeps the socket and
    // hands the session only a QIODevice VIEW of its binary channel, so text
    // messages stay here as the control channel (hello/welcome + logfilter)
    // without any Session plumbing.
    var { HttpServer } = require('qore:httpserver');
    server = new HttpServer();

    // The wire log channel (§6.4) is OPT-IN: records still pass the host's ring
    // and stderr chain (LogCore is process-global), so shipping them to a peer
    // is an explicit choice. Per-session attribution (Log.trackOrigins +
    // setOriginFilter) keeps one peer from reading another's records, and under
    // per-peer authorization the principal's category grant clamps the
    // subscription further — but the transport opt-in stands regardless.
    var logOn = Sys.getenv("QOREJS_SERVE_LOG") === "1";
    var ownCat = logOn ? shared.discoverOwnCategory(function () { print(""); }) : "";

    function sendTo(ws, peer, frame) {
        if (peer.closed) return;
        try { ws.send(JSON.stringify(frame)); } catch (e) {}
    }

    // The single idempotent exit for a ws peer, reached from `closed` and from a
    // failed hello/timeout. Clears the hello timer, retires the log backend
    // (addBackend took ownership; removeBackend is the only way to give it back)
    // and tears down the session if one was ever created.
    function dropPeer(ws, peer, why) {
        if (peer.closed) return;
        peer.closed = true;
        if (peer.helloTimer) { clearTimeout(peer.helloTimer); peer.helloTimer = null; }
        if (peer.logBackend) { Log.removeBackend(peer.logBackend); peer.logBackend = null; }
        var idx = livePeers.indexOf(peer);
        if (idx >= 0) livePeers.splice(idx, 1);
        if (peer.session) teardown(peer.session, why);
    }

    // Create this peer's session and, if the wire log channel is on, its private
    // backend. The one place both paths (non-authz fast path, authz post-hello)
    // go through, so the grant argument is the ONLY difference between them.
    //
    // MUST stay synchronous with respect to the frame that triggers it. The
    // WebSocketDevice is created lazily on the first ws.device() call and only
    // then connects binaryMessageReceived, so any binary the peer already sent —
    // the §7.1 0x03 handshake, which the client emits right behind its hello —
    // is delivered to nothing if this runs a turn later. QWebSocket emits
    // messages in arrival order, so calling device() inside the text handler
    // beats the binary signal; deferring it (a .then(), an async credential
    // lookup) would silently drop the handshake and leave the Screen at a stale
    // 80x24.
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
        // lookupPrincipal, never a bare `principals[f.token]`: the token is
        // peer-supplied and would otherwise resolve inherited Object.prototype
        // members (see loadPrincipals).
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
        // role null  ⇒ non-authz host, full surface (today).
        // role undef ⇒ authz host, awaiting hello (serve nothing until then).
        var peer = { closed: false, sendingLog: false, logBackend: null,
                     principal: null, role: authzConfigured ? undefined : null,
                     logGrant: null, helloTimer: null, session: null };
        livePeers.push(peer);

        // ONE control-channel dispatcher (TEXT frames): hello (identity), then
        // logfilter (the peer's own subscription). The tty stream is binary and
        // never arrives here. Connected at peer creation, so it covers both the
        // non-authz fast path and the authz post-hello path.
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
            // Cap the peers that have connected but not yet identified (§7's
            // bounding, not rate limiting).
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
            // Withhold the session until hello: an unauthenticated socket gets
            // no rendered frame and no log backend. Drop it if it does not
            // identify within the window.
            peer.helloTimer = setTimeout(function () {
                print("✋ dropped — no hello within 5s");
                try { ws.close(4001, "hello timeout"); } catch (e) {}
                dropPeer(ws, peer, "hello timeout");
            }, 5000);
        } else {
            // Non-authz fast path: serve immediately. (authzConfigured is false,
            // so the principal prop is never set and the grant is null =
            // unrestricted.)
            serveNow(ws, peer, null);
        }
    });

    shared.installAuth(server, function (why) { print("✋ " + why); });

    var certFile = Sys.getenv("QOREJS_TLS_CERT");
    var keyFile  = Sys.getenv("QOREJS_TLS_KEY");
    if (scheme === "wss" && !(certFile && keyFile)) {
        print("wss:// needs QOREJS_TLS_CERT and QOREJS_TLS_KEY");
        exit(1);
    }
    var bind2 = shared.listenOn(server, host, port);
    if (!bind2.port) {
        print("listen failed on " + host + ":" + port +
              " (address unavailable, port in use, or bad cert/key)");
        exit(1);
    }
    scheme = bind2.scheme;
    announce(bind2.port);
}
