// The `--remote-state` host: connects to a --serve-state device, generates the module `State` from
// the interface it sends (device-proxy.js), then loads an app document that imports it. Started by
// runRemoteState() in remote-mode.cpp. Settings: docs/tui/15-device-state.md. § without a plan:
// plans/009-tui-remote.md.
//
// An import resolves when the document is compiled, so there is no UI without an interface: if the
// device cannot be reached the program ends, unless QOREJS_DEVICE_CACHE has the interface of an
// earlier connection.
var { WebSocket } = require('qore:httpserver');
var proxy = require(':/qorejs/device-proxy.js');
var shared = require(':/qorejs/remote-shared.js');

// exit() is deferred (quirk #7): callers return.
function fail(msg) { print(msg); exit(1); }

// Held, or it would be collected.
var appRoot = null;

function main() {
    var bind = argv[1] || "";
    // Optional: without it the device is asked for its own (§10.3).
    var appName = argv[2] || "";
    if (!bind)
        return fail("usage: qorejs --remote-state <host:port> [app.qml]");
    // `ble:[name]`: only in the wasm host, where the page has the link (wasm/in-page-socket.*).
    var BLE = bind.indexOf("ble:") === 0;
    if (BLE && typeof BleLink === "undefined")
        return fail("ble: links need the WebAssembly page host (Web Bluetooth)");
    // A scheme in the address wins, else a TLS setting means wss.
    var scheme = "";
    var sm = /^(wss?):\/\/(.*)$/.exec(bind);
    if (sm) { scheme = sm[1]; bind = sm[2]; }
    var colon = BLE ? -1 : bind.lastIndexOf(":");
    var host = BLE ? "ble" : (colon >= 0) ? bind.slice(0, colon) : bind;
    var port = BLE ? (bind.slice(4) || "any") : (colon >= 0) ? bind.slice(colon + 1) : "4242";
    var opts = shared.clientOptions();
    if (!scheme)
        scheme = (opts.caFile || opts.insecure) ? "wss" : "ws";
    var url = BLE ? bind : scheme + "://" + host + ":" + port + "/device";

    // The device's records go into this process's Log under a prefix: `dev.*` is all of them.
    var LOG_PREFIX = Sys.getenv("QOREJS_REMOTE_LOG_PREFIX", "dev.");
    // "": the device sends what its own filter lets through. "off" mutes it.
    var LOG_LEVEL = Sys.getenv("QOREJS_REMOTE_LOG", "");
    function onLogFrame(text) {
        // Every frame comes by here: no second JSON.parse() for those of the state.
        if (text.indexOf('"log"') < 0) return;
        var f;
        try { f = JSON.parse(text); } catch (e) { return; }
        if (f.t !== "log" || !f.rec) return;
        var r = f.rec;
        Log.inject({ level: r.level, category: LOG_PREFIX + r.category,
                     file: r.file, line: r.line, time: r.time, msg: r.msg });
    }

    // The last `iface` frame of each endpoint. Written every time: an interface that has changed
    // cannot be used in this run, but in the next one.
    var CACHE_DIR = Sys.getenv("QOREJS_DEVICE_CACHE", "");
    var cacheFile = CACHE_DIR
        ? CACHE_DIR + "/" + (host + "_" + port).replace(/[^A-Za-z0-9._-]/g, "_") + ".json"
        : "";
    function saveIface(f) {
        if (!cacheFile) return;
        try {
            if (!Fs.mkpath(CACHE_DIR)) throw new Error("cannot create " + CACHE_DIR);
            // Renamed into place: half a file would break the next offline start.
            proxy.writeFile(cacheFile + ".tmp", JSON.stringify(
                { t: "iface", name: f.name, id: f.id, hash: f.hash, iface: f.iface }));
            Fs.remove(cacheFile);
            if (!Fs.move(cacheFile + ".tmp", cacheFile))
                throw new Error("cannot rename into " + cacheFile);
            // wasm: from memory to IndexedDB.
            if (typeof WasmFs !== "undefined") WasmFs.persist();
        } catch (e) {
            console.warn("Device: interface cache not written:", e.message);
        }
    }
    function loadIface() {
        if (!cacheFile) return null;
        var fd = new QFile(cacheFile);
        if (!fd.exists() || !fd.open(QIODevice.ReadOnly)) return null;
        var text = fd.readAll().toString();
        fd.close();
        var f;
        try { f = JSON.parse(text); } catch (e) { f = null; }
        if (!f || f.t !== "iface" || proxy.frameError(f)) {
            console.warn("Device: ignoring unreadable interface cache " + cacheFile);
            return null;
        }
        return f;
    }
    // wasm: the page then asks for a token. Also after start(), when the app came from the cache.
    function notifyRefusal(f) {
        if (f.code === "unauthorized" && typeof WasmPage !== "undefined")
            WasmPage.notify("unauthorized", f.msg || "");
    }
    function onErrorFrame(text) {
        if (text.indexOf('"error"') < 0) return;
        var f;
        try { f = JSON.parse(text); } catch (e) { return; }
        if (f.t === "error") notifyRefusal(f);
    }
    function onIfaceFrame(text) {
        if (text.indexOf('"iface"') < 0) return;
        var f;
        try { f = JSON.parse(text); } catch (e) { return; }
        // One that start() refuses must not be kept: the next offline start would fail on it.
        if (f && f.t === "iface" && !proxy.frameError(f)) saveIface(f);
    }

    // Only with an app document of our own: the device's is there once it answers.
    var cached = appName ? loadIface() : null;

    // BLE: none, the link waits for a tap in the browser's list of devices.
    var TIMEOUT = parseInt(Sys.getenv("QOREJS_CONNECT_TIMEOUT", BLE ? "0" : "10000"), 10);
    var deadline = null;

    // A lost link freezes the UI (§10.8), it does not end the program: runRemoteState() has switched
    // off the auto-quit.

    var ws = BLE ? BleLink : new WebSocket();
    var connected = false;      // did the socket ever come up? (see onEarlyClose)
    // Up here because V4 refuses to read a `var` that is declared further down.
    var srcDeadline = null;     // waiting for a device-served app document

    // Before the interface is there every failure ends the program, and is reported once: a
    // refused connection emits both `closed` and `error`.
    function detachEarly() {
        ws.error.disconnect(onEarlyError);
        ws.closed.disconnect(onEarlyClose);
        ws.message.disconnect(onFirstFrame);
        clearTimeout(deadline);
    }
    function failEarly(msg) {
        detachEarly();
        return fail(msg);
    }
    function onEarlyError(e) {
        return failEarly("cannot reach device at " + bind + ": " + e);
    }
    // A device that refuses the upgrade, or dies in the handshake, just closes. If there is no
    // device, `closed` comes too, and before `error`: `connected` tells the two apart.
    function onEarlyClose(code, reason) {
        if (!connected)
            return failEarly("cannot reach device at " + bind +
                             " (connection refused or host unreachable)");
        return failEarly("device at " + bind +
                         " closed the connection before sending its interface" +
                         " (code " + code + (reason ? ": " + reason : "") + ")");
    }
    function onFirstFrame(text) {
        var f;
        try { f = JSON.parse(text); } catch (e) { return; }
        if (f.t === "error") {
            notifyRefusal(f);
            return failEarly("device refused the connection: " + f.msg);
        }
        if (f.t !== "iface") return;              // the device sends it first
        detachEarly();                            // from here on the relay owns the socket
        return start(f);
    }
    ws.message.connect(onIfaceFrame);
    ws.connected.connect(function () {
        connected = true;
        // A device with authorization keeps its interface back until the hello, others ignore it.
        // QOREJS_REMOTE_TOKEN, sent with the upgrade, is the same for all peers and cannot name one,
        // so there is a second setting. With the first one only, this peer is "@" to the device.
        ws.send(JSON.stringify({ t: "hello",
                                 token: Sys.getenv("QOREJS_REMOTE_PRINCIPAL_TOKEN") ||
                                        Sys.getenv("QOREJS_REMOTE_TOKEN") || "",
                                 proto: 1 }));
        // The socket was not open when start() ran.
        if (cached && LOG_LEVEL)
            ws.send(JSON.stringify({ t: "logfilter", "default": LOG_LEVEL }));
    });

    // `offline`: f came from the cache and the socket is not open yet.
    function start(f, offline) {
        // The frame is the peer's word: see frameError() in device-proxy.js.
        var unusable = proxy.frameError(f);
        if (unusable) return fail("device sent an unusable interface: " + unusable);
        var name = f.name || "Device1";
        var source = proxy.generateType(name, f.iface, f.id);
        var files = proxy.moduleFiles([{ name: name, source: source }]);
        files["holder.qml"] =
            "import QtQml\nimport " + proxy.MODULE + "\nQtObject { property var r: Remote }\n";
        var root = __qoreMountFiles(files);
        addImportPath(root);

        var dump = Sys.getenv("QOREJS_PROXY_DUMP");
        if (dump) proxy.writeModule(dump, [{ name: name, source: source }]);

        // The relay takes over the socket before the app loads. From JS a singleton can be reached
        // only through a document that imports it.
        var hcomp = Qt.createComponent(shared.docUrl(root + "/holder.qml"));
        if (hcomp.status === 3 /* Error */)
            return fail("generated module failed to load: " + hcomp.errorString());
        var holder = hcomp.createObject(null);
        if (!holder) return fail("relay holder failed: " + hcomp.errorString());
        var remote = holder.r;
        holder.destroy();
        remote.adopt(ws, url, f.hash || "", !offline, opts);

        // Beside the relay, which knows nothing of logging.
        ws.message.connect(onLogFrame);
        ws.message.connect(onErrorFrame);
        // wasm: a login that has expired looks like a lost link here, so on `disconnected` the page
        // asks /_qore/session itself.
        if (typeof WasmPage !== "undefined") {
            ws.connected.connect(function () { WasmPage.notify("connected", ""); });
            ws.closed.connect(function () { WasmPage.notify("disconnected", ""); });
        }
        if (LOG_LEVEL && !offline)
            ws.send(JSON.stringify({ t: "logfilter", "default": LOG_LEVEL }));

        if (appName)
            return loadApp(shared.docUrl(appName), appName);

        // The documents of the device stay in memory, like the generated module.
        ws.message.connect(onSrcFrame);
        ws.send(JSON.stringify({ t: "srcget" }));
        srcDeadline = setTimeout(function () {
            fail("device sent no app document (is QOREJS_SERVE_SOURCE set on it?)");
        }, 5000);
    }

    function loadApp(url, label) {
        var comp = Qt.createComponent(url);
        if (comp.status === 3 /* Error */)
            return fail("cannot load " + label + ": " + comp.errorString());
        // In the wasm host the app is a Wui document. Its Page needs the channel as an initial
        // property (lib/wui/wui-page.h).
        var hasChannel = (function () { return this; })().WuiChannel !== undefined;
        appRoot = hasChannel ? comp.createObject(null, { channel: WuiChannel })
                             : comp.createObject(null);
        if (!appRoot) return fail("createObject failed: " + comp.errorString());
    }

    // A base name: no separator of any system, no `..`, no leading dot, no control characters.
    function isSafeName(name) {
        var s = String(name || "");
        return s.length > 0 && s.length < 256 &&
               /^[A-Za-z0-9._-]+$/.test(s) &&
               s.charAt(0) !== "." && s.indexOf("..") < 0;
    }

    function onSrcFrame(text) {
        if (text.indexOf('"src"') < 0 && text.indexOf('"error"') < 0) return;
        var f;
        try { f = JSON.parse(text); } catch (e) { return; }
        if (f.t === "error" && !appName) {
            clearTimeout(srcDeadline);
            ws.message.disconnect(onSrcFrame);
            return fail("device refused source serving: " + f.msg);
        }
        if (f.t !== "src") return;
        clearTimeout(srcDeadline);
        ws.message.disconnect(onSrcFrame);
        // The names come from the device and become paths here. It only ever sends base names: if
        // one is not, the whole bundle is refused.
        var names = Object.keys(f.files || {});
        for (var i = 0; i < names.length; i++)
            if (!isSafeName(names[i]))
                return fail("device sent an unsafe file name: " + names[i]);
        if (!isSafeName(f.entry))
            return fail("device sent an unsafe entry name: " + f.entry);
        var srcDir = __qoreMountFiles(f.files);
        return loadApp(shared.docUrl(srcDir + "/" + f.entry), f.entry + " (from device)");
    }

    ws.sslErrors.connect(function (errs) { console.warn("TLS:", errs.join("; ")); });

    if (cached) {
        // Types from the cache, the app at once, the link later: no link is Remote.connected ===
        // false, not the end. If the interface has changed, the first `iface` tells (§10.14).
        start(cached, true);
        if (!appRoot) return;               // start() already failed
        ws.open(url, opts);
        return;
    }

    if (TIMEOUT > 0) deadline = setTimeout(function () {
        failEarly("cannot reach device at " + bind +
                  " (no interface after " + TIMEOUT + "ms)");
    }, TIMEOUT);
    ws.error.connect(onEarlyError);
    ws.closed.connect(onEarlyClose);
    ws.message.connect(onFirstFrame);
    ws.open(url, opts);
}

main();
