// qorejs `--serve` host — embedded (qrc:/qorejs/serve-host.js), driven by
// runServe() in remote-mode.cpp. Serves any Screen-rooted .qml over TCP: each
// client that connects gets its own `Session` — an isolated QQmlEngine on this
// same thread and tracker — holding its own Screen, whose transport is the
// socket (StreamTty, via the ttyDevice property). The host stays up across
// sessions; a client disconnect tears that session down and waits for the next.
//
// Isolation is per connection: two clients do NOT share globals, the require
// cache, or singletons (plans/tui-terminal-abstraction.md §7.3). The cost, as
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
//                                message = JSON control (the log channel).
//   ws://0.0.0.0:4242   -> ws   (explicit)
//   tcp://0.0.0.0:4242  -> raw TCP — the lean original path: one byte stream,
//                                no control channel, no TLS, no auth.
//
// StreamTty is transport-blind (it wraps any QIODevice), so the §7.1 framing
// (0x01 keys / 0x02 resize / 0x03 handshake) is IDENTICAL on both — on ws it
// simply travels inside binary messages. Nothing in lib/tui changes.
//
// argv (set by runServe): argv[1] = target .qml, argv[2] = optional [scheme://]host:port
// (default 0.0.0.0:4242). No async/await (V4, quirk #2) — plain callbacks.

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

// Resolve the served .qml to a file:// URL (absolute as-is, else against CWD).
function qmlUrl(name) {
    var abs = (name.charAt(0) === "/") ? name : new QDir(name).absolutePath();
    return "file://" + abs;
}

// A QQmlComponent is engine-bound, so it cannot be built once and reused across
// session engines; each session compiles the document itself. Fail fast anyway —
// a throwaway session tells us at startup whether the document even loads.
var url = qmlUrl(qmlName);
var probe = new Session();
if (!probe.valid) {
    print("cannot start:", probe.errorString);
    exit(1);
}
if (!probe.compile(url)) {          // compile only: instantiating would seize the tty
    print("could not load", qmlName, ":", probe.errorString);
    exit(1);
}
probe.destroy();

var live = [];        // live {session, close} — a Session is GC-owned, so the
                      // host MUST hold a reference to every one of them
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
// WebSocketDevice are the same thing from here. Returns the Session, or null if
// it was refused (the caller closes its own transport).
function startSession(device, refuse, closeTransport) {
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
    // ttyDevice must be an INITIAL property: the Screen swaps in the StreamTty
    // during componentComplete, so a later set would be too late.
    if (!s.load(url, { ttyDevice: device })) {
        print("could not load", qmlName, ":", s.errorString);
        s.destroy();
        refuse("load failed: " + s.errorString);
        return null;
    }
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
}

var server = null;    // held for process lifetime (§10.5a: a GC'd server closes
                      // its listener and deletes live socket wrappers)

if (scheme === "tcp") {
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
        if (!startSession(sock, function () { sock.close(); }))
            return;
    });
} else {
    // ws / wss — one HttpServer, one endpoint. The host keeps the socket and
    // hands the session only a QIODevice VIEW of its binary channel, so text
    // messages stay here as the control channel without any Session plumbing.
    var { HttpServer } = require('qore:httpserver');
    var shared = require(':/qorejs/remote-shared.js');
    server = new HttpServer();

    // The log channel (§6.4) is OPT-IN here, unlike the state seam's. LogCore is
    // process-global, so records carry no session identity: a subscriber sees
    // the WHOLE host's records, including the documents other clients are
    // running. That is a disclosure between tenants, so it takes an explicit
    // QOREJS_SERVE_LOG and should be paired with QOREJS_REMOTE_TOKEN.
    var logOn = Sys.getenv("QOREJS_SERVE_LOG") === "1";
    var ownCat = logOn ? shared.discoverOwnCategory(function () { print(""); }) : "";

    server.ws('/screen', function (ws) {
        var peer = { closed: false, sendingLog: false };
        var s = startSession(ws.device(), function (why) {
            ws.send(JSON.stringify({ t: "error", msg: why }));
            ws.close(1013, "busy");             // 1013 = try again later
        }, function () { ws.close(1000, "session ended"); });
        if (!s) return;

        if (logOn) {
            peer.logBackend = shared.attachLogBackend(
                peer, function (text) { ws.send(text); }, ownCat);
            // The containment the channel's opt-in used to stand in for: one
            // engine per client, one process-global LogCore, so without this a
            // subscriber reads every other client's document output. Set on the
            // backend (not in its category rules) so the peer's own
            // {t:"logfilter"} cannot widen it back.
            peer.logBackend.setOriginFilter(s.origin);
            // TEXT frames from the client are control only — today, a narrowing
            // of its own log subscription. The tty stream is binary and never
            // arrives here.
            ws.message.connect(function (text) {
                var f;
                try { f = JSON.parse(text); } catch (e) { return; }
                if (f && f.t === "logfilter")
                    shared.applyLogFilter(peer.logBackend, f, ownCat);
            });
        }

        ws.closed.connect(function () {
            if (!peer.closed) {
                peer.closed = true;
                // addBackend took ownership; removeBackend is the only way to
                // give it back, or the host accrues a dead sink per client.
                if (peer.logBackend) Log.removeBackend(peer.logBackend);
                peer.logBackend = null;
            }
            teardown(s, "client gone");
        });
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
