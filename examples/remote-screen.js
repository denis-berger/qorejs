#!/usr/bin/env qorejs
// Serve a Tui Screen over a TCP socket — the "remote UI" seam
// (plans/011-tui-terminal-abstraction.md Slice 2 / §7.1). A Screen normally renders
// to the local terminal (fd 0/1); here the host hands it a connected QTcpSocket
// via the `ttyDevice` property and the Screen wraps it in a StreamTty, so frames
// render out over the socket and keystrokes arrive back over it.
//
// NOTE: this mechanism is now a first-class binary mode — `qorejs --serve
// <app.qml> [host:port]` and `qorejs --remote-ui <host:port>` (see
// docs/tui/14-remote.md). This example is kept as the readable, self-contained
// reference for HOW the serve loop works under those flags.
//
// By default this is a SELF-CONTAINED loopback demo: it also opens a client that
// connects to its own server, handshakes, reads the rendered frame, and sends 'q'
// — so it runs unattended (and in the example test suite). Pass `--serve` to skip
// the loopback half and wait for a REAL external client
// (examples/tui/remote-screen-client.qml):
//
//   qorejs examples/remote-screen.js --serve
//
// `--serve` can serve ANY Screen-rooted .qml, not just the default demo — give
// the path as the next arg (resolved against the CWD, or absolute). e.g. drive
// the whole widget gallery from another terminal:
//
//   qorejs examples/remote-screen.js --serve examples/tui/tui-gallery.qml
//
// §7.1: the client opens with a HANDSHAKE frame (cols/rows/tier) so the Screen's
// StreamTty becomes ready and the first frame renders at the advertised size;
// keystrokes back are framed KEYS, and resize arrives in-band. A served .qml that
// calls Qt.quit()/exit() ends the session (and, in --serve, the host); one that
// emits `done` or whose client disconnects just ends that session and the host
// waits for the next client.
//
// Note (V4, quirk #2): no async/await — plain callbacks.

var { QTcpServer, QTcpSocket } = require('qore:network');

// --- args: [--serve] [qml] ---
var rest = argv.slice(1);                 // drop the script path
var serve = false;
var qmlGiven = "";
for (var i = 0; i < rest.length; i++) {
    if (rest[i] === "--serve") serve = true;
    else if (rest[i].indexOf("--") !== 0 && !qmlGiven) qmlGiven = rest[i];
}
var qmlName = qmlGiven || "remote-screen.qml";
var qmlDefault = !qmlGiven;

// qorejs control frame: [type:u8][len:u32 BE][payload]. Header bytes are all
// <0x80 so a JS string -> QByteArray (UTF-8) reproduces them byte-for-byte.
// (Only the self-contained loopback client below uses it.)
function frame(type, payload) {
    var n = payload.length;
    return String.fromCharCode(type, (n >> 24) & 255, (n >> 16) & 255,
                               (n >> 8) & 255, n & 255) + payload;
}

// Resolve the served .qml to a file:// URL: the default lives beside this script
// (__dirname); an explicit path is resolved against the CWD (or used absolute).
function qmlUrl(name) {
    var abs;
    if (name.charAt(0) === "/") {
        abs = name;
    } else if (qmlDefault) {
        abs = __dirname + "/" + name;
    } else {
        abs = new QDir(name).absolutePath();   // relative to CWD -> absolute
    }
    return "file://" + abs;
}

var comp = Qt.createComponent(qmlUrl(qmlName));
if (comp.status === 3 /* Error */) {
    print("could not load", qmlName, ":", comp.errorString());
    exit(1);
}

var server = new QTcpServer();
if (!server.listen("127.0.0.1", 0)) {          // ephemeral loopback port
    print("listen failed:", server.errorString());
    exit(1);
}
var port = server.serverPort();
print("serving " + qmlName + " on 127.0.0.1:" + port +
      (serve ? "  (--serve: waiting for a client)" : ""));

var live = [];        // live Screens (premature-GC guard; drained on teardown)

// Round-trip watchdog only matters for the self-contained loopback demo; in
// --serve we wait indefinitely for clients to come and go.
var watchdog = serve ? null : setTimeout(function () {
    print("timed out waiting for the round-trip");
    exit(1);
}, 5000);

// End one served session. In --serve the host stays up for the next client; in
// the demo it exits (the loopback client's 'q' is the whole point).
function teardown(s, why) {
    var idx = live.indexOf(s);
    if (idx < 0) return;                        // already torn down (done + closed both fired)
    live.splice(idx, 1);
    s.destroy();                               // ~StreamTty closes the socket -> client disconnects
    if (serve) {
        print("session ended (" + why + ") — waiting for the next client");
    } else {
        if (watchdog) clearTimeout(watchdog);
        print("client disconnected — Screen torn down, host resumes");
        exit(0);
    }
}

// Server side: a client connected — wrap its socket as the Screen's transport.
server.newConnection.connect(function () {
    var sock = server.nextPendingConnection();
    var s = comp.createObject(null, { ttyDevice: sock });
    if (!s) {
        print("createObject failed:", comp.errorString());
        exit(1);
    }
    live.push(s);

    // 'q'/Ctrl-C in a `done`-emitting payload (the default demo) ends the session;
    // a client disconnect (closed) ends it from the other direction. A payload
    // that calls Qt.quit()/exit() ends the whole host directly.
    if (s.done) s.done.connect(function () { teardown(s, "quit"); });
    s.closed.connect(function () { teardown(s, "client gone"); });
});

if (!serve) {
    // --- Loopback client: stands in for a remote terminal so the demo self-runs ---
    var client = new QTcpSocket();
    var recv = "";
    client.readyRead.connect(function () {
        var chunk = client.readAll().toString();
        recv += chunk;
        if (recv.indexOf("remote") >= 0 && !client.__answered) {
            client.__answered = true;
            var visible = recv.replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "").trim();
            print("--- client received frame ---");
            print(visible);
            print("--- sending 'q' ---");
            client.write(frame(0x01, "q"));        // framed KEYS back over the socket
        }
    });
    // §7.1: open with the handshake so the Screen becomes ready and renders at the
    // advertised size, entering the alt-screen.
    client.connected.connect(function () {
        client.write(frame(0x03, JSON.stringify({ cols: 80, rows: 24, tier: "truecolor" })));
    });
    client.connectToHost("127.0.0.1", port);
}
