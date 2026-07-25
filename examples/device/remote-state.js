#!/usr/bin/env qorejs
// requires: httpserver
// Rung-5 device-state seam — CLIENT host (plans/tui-remote.md §6.2).
//
// Connects to a serve-state.js device, codegens the `Device` proxy module from
// the InterfaceDesc it sends, then loads an ordinary app document that just
// `import Device`. The app is transport-unaware: "the import is the seam".
//
// Run:  qorejs examples/device/remote-state.js <host:port> <app.qml>
//       QOREJS_PROXY_DUMP=<dir>  also writes the generated sources there
//       QOREJS_CONNECT_TIMEOUT   ms to wait for the device (default 10000)
//
// Why a host script and not `qorejs app.qml`: `import Device` resolves when the
// app document is COMPILED, so the proxies must exist first. A consequence worth
// knowing — no connection means no types, hence no UI: an initial connect
// failure exits nonzero here, where the POC could run a document with
// Remote.connected === false. Freeze-on-disconnect (§10.8) still applies once
// connected.
//
// No async/await (V4, quirk #2) — plain callbacks.
var { WebSocket } = require('qore:httpserver');
var proxy = require(__dirname + '/../../lib/device-proxy.js');

// --- args ---
var bind = argv[1] || "";
var appName = argv[2] || "";
if (!bind || !appName) {
    print("usage: qorejs remote-state.js <host:port> <app.qml>");
    exit(1);
}
var colon = bind.lastIndexOf(":");
var host = (colon >= 0) ? bind.slice(0, colon) : bind;
var port = (colon >= 0) ? bind.slice(colon + 1) : "4242";
var url = "ws://" + host + ":" + port + "/device";

function qmlUrl(name) {
    var abs = (name.charAt(0) === "/") ? name : new QDir(name).absolutePath();
    return "file://" + abs;
}

// Kept alive for the process lifetime: the temp dir holds the generated module
// the engine loads types from, and the app root would otherwise be collected.
var tmp = null;
var appRoot = null;

var TIMEOUT = parseInt(Sys.getenv("QOREJS_CONNECT_TIMEOUT", "10000"), 10);
var deadline = setTimeout(function () {
    print("cannot reach device at " + bind + " (no interface after " + TIMEOUT + "ms)");
    exit(1);
}, TIMEOUT);

// Keep the event loop alive for the app document's lifetime: this is a UI host,
// so it quits on Qt.exit()/Qt.quit(), never on the idle auto-quit (a dropped
// link must freeze the UI, §10.8, not end the process). Same contract the
// C++ modes state with tracker.disableAutoQuit(); a script's door onto it is a
// long-lived timer.
var keepAlive = setInterval(function () {}, 3600000);

var ws = new WebSocket();

// Until the interface arrives there is nothing to render, so a transport error
// is fatal here. Once the relay has adopted the socket, disconnect/error is its
// business (freeze + Remote.connected, §10.8).
function onEarlyError(e) {
    print("cannot reach device at " + bind + ": " + e);
    exit(1);
}
// A close before the interface arrives is equally fatal, and is NOT always
// preceded by an error: a device that refuses the upgrade, or dies during the
// handshake, just closes. Without this the failure would surface only as the
// connect deadline expiring, blaming a timeout for a refusal.
function onEarlyClose(code, reason) {
    print("device at " + bind + " closed the connection before sending its interface" +
          " (code " + code + (reason ? ": " + reason : "") + ")");
    exit(1);
}
function onFirstFrame(text) {
    var f;
    try { f = JSON.parse(text); } catch (e) { return; }
    // exit() is deferred (quirk #7), so the device's close still lands after
    // this — drop the close handler or the refusal prints twice.
    if (f.t === "error") {
        ws.closed.disconnect(onEarlyClose);
        print("device refused the connection: " + f.msg);
        exit(1);
    }
    if (f.t !== "iface") return;                 // the device sends it first
    ws.message.disconnect(onFirstFrame);         // from here on the relay owns the socket
    ws.error.disconnect(onEarlyError);
    ws.closed.disconnect(onEarlyClose);
    clearTimeout(deadline);
    start(f);
}
ws.error.connect(onEarlyError);
ws.closed.connect(onEarlyClose);
ws.message.connect(onFirstFrame);

function start(f) {
    // 1) codegen the proxy module into a private import dir.
    var name = f.name || "Device1";
    var source = proxy.generateType(name, f.iface, f.id);
    tmp = new QTemporaryDir();
    if (!tmp.isValid()) { print("cannot create a temp dir: " + tmp.errorString()); exit(1); }
    proxy.writeModule(tmp.path(), [{ name: name, source: source }]);
    addImportPath(tmp.path());

    var dump = Sys.getenv("QOREJS_PROXY_DUMP");
    if (dump) proxy.writeModule(dump, [{ name: name, source: source }]);

    // 2) hand the live socket to the relay singleton BEFORE the app loads, so
    //    the device (single-client, §10.5) only ever sees this one connection.
    //    Reaching a singleton from JS needs an importing document: load a
    //    throwaway one (same trick as runtime-setup.cpp's aliasQoreSingletons).
    var holderPath = tmp.path() + "/holder.qml";
    proxy.writeFile(holderPath,
        "import QtQml\nimport " + proxy.MODULE + "\nQtObject { property var r: Remote }\n");
    var hcomp = Qt.createComponent("file://" + holderPath);
    if (hcomp.status === 3 /* Error */) {
        print("generated module failed to load: " + hcomp.errorString());
        exit(1);
    }
    var holder = hcomp.createObject(null);
    if (!holder) { print("relay holder failed: " + hcomp.errorString()); exit(1); }
    var remote = holder.r;
    holder.destroy();
    remote.adopt(ws, url, f.hash || "");

    // 3) load the app document — `import Device` now resolves to the proxies.
    var comp = Qt.createComponent(qmlUrl(appName));
    if (comp.status === 3 /* Error */) {
        print("cannot load " + appName + ": " + comp.errorString());
        exit(1);
    }
    appRoot = comp.createObject(null);
    if (!appRoot) { print("createObject failed: " + comp.errorString()); exit(1); }
}

ws.open(url);
