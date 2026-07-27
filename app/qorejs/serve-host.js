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
// argv (set by runServe): argv[1] = target .qml, argv[2] = optional host:port
// (default 0.0.0.0:4242). No async/await (V4, quirk #2) — plain callbacks.

var { QTcpServer } = require('qore:network');

// --- args ---
var qmlName = argv[1] || "";
if (!qmlName) {
    print("usage: qorejs --serve <app.qml> [host:port]");
    exit(1);
}
var bind = argv[2] || "0.0.0.0:4242";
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

var server = new QTcpServer();
if (!server.listen(host, port)) {
    // QTcpServer::errorString() isn't exposed on the JS wrapper; report the bind.
    print("listen failed on " + host + ":" + port +
          " (address unavailable or port in use)");
    exit(1);
}
print("serving " + qmlName + " on " + host + ":" + server.serverPort() +
      " — waiting for clients");

var live = [];        // live Sessions — a Session is GC-owned, so the host MUST
                      // hold a reference to every one of them

// End one served session; the host stays up for the next client.
function teardown(s, why) {
    var idx = live.indexOf(s);
    if (idx < 0) return;                        // already torn down (done + closed both fired)
    live.splice(idx, 1);
    s.destroy();                               // ~StreamTty closes the socket -> client disconnects
    print("session ended (" + why + ") — waiting for the next client");
}

// A client connected — give it its own engine and wrap its socket as that
// session's Screen transport.
server.newConnection.connect(function () {
    var sock = server.nextPendingConnection();

    var s = new Session();
    if (!s.valid) {                             // live-engine cap (QOREJS_MAX_SESSIONS)
        print("refusing connection: " + s.errorString);
        sock.close();
        return;
    }
    // ttyDevice must be an INITIAL property: the Screen swaps in the StreamTty
    // during componentComplete, so a later set would be too late.
    if (!s.load(url, { ttyDevice: sock })) {
        print("could not load", qmlName, ":", s.errorString);
        s.destroy();
        sock.close();
        return;
    }
    live.push(s);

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
});
