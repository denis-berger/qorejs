#!/usr/bin/env qorejs
// A Tui Screen over a TCP socket. The host gives it a connected QTcpSocket as `ttyDevice`: frames go
// out over it, keys come back. `qorejs --serve <app.qml>` does this for real (docs/tui/14-remote.md);
// here is how it works.
//
//   qorejs examples/remote-screen.js                      # a client of its own that types "q"
//   qorejs examples/remote-screen.js --serve [app.qml]    # waits for remote-screen-client.qml
//
// The client begins with its size and colours, and sends keys and new sizes in frames. A document
// that emits `done`, or a client that goes, ends that session; Qt.quit() in it ends the host.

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

// [type:u8][len:u32 BE][payload]. The bytes of the header are below 0x80, so they are the same as
// UTF-8. For the client below.
function frame(type, payload) {
    var n = payload.length;
    return String.fromCharCode(type, (n >> 24) & 255, (n >> 16) & 255,
                               (n >> 8) & 255, n & 255) + payload;
}

// The default is beside this script, a path is from the current folder.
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

// For the demo only: with --serve clients come and go.
var watchdog = serve ? null : setTimeout(function () {
    print("timed out waiting for the round-trip");
    exit(1);
}, 5000);

// With --serve the host waits for the next client.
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

server.newConnection.connect(function () {
    var sock = server.nextPendingConnection();
    var s = comp.createObject(null, { ttyDevice: sock });
    if (!s) {
        print("createObject failed:", comp.errorString());
        exit(1);
    }
    live.push(s);

    // Either side may end it.
    if (s.done) s.done.connect(function () { teardown(s, "quit"); });
    s.closed.connect(function () { teardown(s, "client gone"); });
});

if (!serve) {
    // --- The client: a terminal elsewhere ---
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
    // The size: with it the Screen is ready and draws.
    client.connected.connect(function () {
        client.write(frame(0x03, JSON.stringify({ cols: 80, rows: 24, tier: "truecolor" })));
    });
    client.connectToHost("127.0.0.1", port);
}
