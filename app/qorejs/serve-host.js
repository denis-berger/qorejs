// qorejs `--serve` host — embedded (qrc:/qorejs/serve-host.js), driven by
// runServe() in remote-mode.cpp. Serves any Screen-rooted .qml over TCP: each
// client that connects gets its own Screen whose transport is the socket
// (StreamTty, via the ttyDevice property). The host stays up across sessions —
// a client disconnect tears down that Screen and waits for the next.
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

var comp = Qt.createComponent(qmlUrl(qmlName));
if (comp.status === 3 /* Error */) {
    print("could not load", qmlName, ":", comp.errorString());
    exit(1);
}

var server = new QTcpServer();
if (!server.listen(host, port)) {
    // QTcpServer::errorString() isn't exposed on the JS wrapper; report the bind.
    print("listen failed on " + host + ":" + port +
          " (address unavailable or port in use)");
    exit(1);
}
print("serving " + qmlName + " on " + host + ":" + server.serverPort() +
      " — waiting for clients");

var live = [];        // live Screens (premature-GC guard; drained on teardown)

// End one served session; the host stays up for the next client.
function teardown(s, why) {
    var idx = live.indexOf(s);
    if (idx < 0) return;                        // already torn down (done + closed both fired)
    live.splice(idx, 1);
    s.destroy();                               // ~StreamTty closes the socket -> client disconnects
    print("session ended (" + why + ") — waiting for the next client");
}

// A client connected — wrap its socket as the new Screen's transport.
server.newConnection.connect(function () {
    var sock = server.nextPendingConnection();
    var s = comp.createObject(null, { ttyDevice: sock });
    if (!s) {
        print("createObject failed:", comp.errorString());
        return;
    }
    live.push(s);

    // A `done`-emitting payload (e.g. 'q'/Ctrl-C) ends the session; a client
    // disconnect (closed) ends it from the other direction. A payload that calls
    // Qt.quit()/exit() ends the whole host directly.
    if (s.done) s.done.connect(function () { teardown(s, "quit"); });
    s.closed.connect(function () { teardown(s, "client gone"); });
});
