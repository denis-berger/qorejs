// qorejs `--remote-state` host — embedded (qrc:/qorejs/remote-state-host.js),
// driven by runRemoteState() in remote-mode.cpp. The rung-5 device-state seam,
// CLIENT half (plans/009-tui-remote.md §6.2).
//
// Connects to a `--serve-state` device, codegens the `Device` proxy module from
// the InterfaceDesc it sends, then loads an ordinary app document that just
// `import Device`. The app is transport-unaware: "the import is the seam".
//
// argv (set by runRemoteState, passed through verbatim): argv[1] = host:port,
// argv[2] = app .qml. Needs the OPTIONAL Qore.HttpServer plugin — a build
// without QOREJS_BUILD_HTTPSERVER throws at the require below.
//       QOREJS_PROXY_DUMP=<dir>  also writes the generated sources there
//       QOREJS_CONNECT_TIMEOUT   ms to wait for the device (default 10000)
//       QOREJS_REMOTE_LOG        min level for the device's log channel (§6.4):
//                                dbg/inf/wrn/err, or "off" to mute it. Unset =
//                                whatever the device's own gate passes.
//       QOREJS_REMOTE_LOG_PREFIX category prefix for injected device records
//                                (default "dev.")
//       QOREJS_REMOTE_TOKEN      admission secret (upgrade header), shared
//       QOREJS_REMOTE_PRINCIPAL_TOKEN  this peer's identity for the `hello`
//                                (defaults to QOREJS_REMOTE_TOKEN)
//       QOREJS_DEVICE_CACHE=<dir>  offline start (plans/027-wui-local-home.md §4):
//                                every `iface` frame is cached there per
//                                endpoint; a later start WITH an app document
//                                and a cached entry loads the app at once,
//                                Remote.connected === false until the device
//                                answers. Unset = no cache, connect-or-exit.
//
// Why a host script and not `qorejs app.qml`: `import Device` resolves when the
// app document is COMPILED, so the proxies must exist first. A consequence worth
// knowing — no connection means no types, hence no UI: an initial connect
// failure exits nonzero here, unless QOREJS_DEVICE_CACHE holds the interface
// from an earlier connect (then the app starts offline, see main()).
// Freeze-on-disconnect (§10.8) still applies once connected.
//
// No async/await (V4, quirk #2) — plain callbacks.
var { WebSocket } = require('qore:httpserver');
// The generator ships INSIDE the binary (qrc), so this resolves with no install
// path and no source tree. Its __dirname is then ":/qorejs", which is exactly
// where device-remote.qml is embedded — so writeModule's relay copy needs no
// knowledge of either seam. lib/device-proxy.js is still required from disk by
// tests/test-device-codegen.js; one file, two doors.
var proxy = require(':/qorejs/device-proxy.js');
// TLS trust + credential knobs, shared with the screen seam.
var shared = require(':/qorejs/remote-shared.js');

// exit() is DEFERRED (quirk #7): it schedules the loop's exit and returns, so
// the statement after it still runs. Every failure path therefore has to unwind
// itself — hence one `return fail(msg)` idiom and a main() to return out of.
function fail(msg) { print(msg); exit(1); }

// Kept alive for the process lifetime: the temp dir holds the generated module
// the engine loads types from, and the app root would otherwise be collected.
var tmp = null;
var appRoot = null;

function main() {
    // --- args ---
    var bind = argv[1] || "";
    // The app document is OPTIONAL: with none, the client asks the device for
    // its own (§10.3) and runs that. A device only answers when it was started
    // with QOREJS_SERVE_SOURCE.
    var appName = argv[2] || "";
    if (!bind)
        return fail("usage: qorejs --remote-state <host:port> [app.qml]");
    // `ble:[name]` — the BLE link kind (plans/027-wui-local-home.md §8.3), wasm
    // page host only: the page owns Web Bluetooth and hands whole frames to
    // the global `BleLink` (wasm/in-page-socket.*), a WebSocket look-alike.
    var BLE = bind.indexOf("ble:") === 0;
    if (BLE && typeof BleLink === "undefined")
        return fail("ble: links need the WebAssembly page host (Web Bluetooth)");
    // An explicit ws://|wss:// scheme is accepted and wins; otherwise TLS is
    // chosen by the client knobs (QOREJS_TLS_CA / QOREJS_TLS_INSECURE).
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

    function qmlUrl(name) {
        // An embedded app document (the WebAssembly host's — no filesystem to
        // load it from): qrc:/... as given, :/... spelled as its qrc: URL.
        if (name.indexOf("qrc:") === 0) return name;
        if (name.indexOf(":/") === 0) return "qrc" + name;
        var abs = (name.charAt(0) === "/") ? name : new QDir(name).absolutePath();
        return "file://" + abs;
    }

    // --- log channel (§6.4) ---
    // The device's records arrive as `log` frames on the state socket and are
    // INJECTED into this process's Log, so they land in history(), a LogView and
    // every local backend as if logged here — one ring, both halves. The
    // category is prefixed (default "dev.") so a device's "net" is telling apart
    // from the client's own, and so a filter can address the whole remote half
    // at once (Log.setRules / a backend's "dev.*" key).
    var LOG_PREFIX = Sys.getenv("QOREJS_REMOTE_LOG_PREFIX", "dev.");
    // Empty (the default) sends no control frame: the device ships whatever its
    // own gate let through. "off" mutes the channel; any level narrows it.
    var LOG_LEVEL = Sys.getenv("QOREJS_REMOTE_LOG", "");
    function onLogFrame(text) {
        // This slot sees EVERY frame (the relay has its own slot on the same
        // signal), so reject the state traffic on the string before paying for a
        // second JSON.parse of it.
        if (text.indexOf('"log"') < 0) return;
        var f;
        try { f = JSON.parse(text); } catch (e) { return; }
        if (f.t !== "log" || !f.rec) return;
        var r = f.rec;
        Log.inject({ level: r.level, category: LOG_PREFIX + r.category,
                     file: r.file, line: r.line, time: r.time, msg: r.msg });
    }

    // --- interface cache (wui-local-home §4) ---
    // One file per endpoint, holding the last `iface` frame verbatim. Written
    // on EVERY iface (first connect and each reconnect), so a device whose
    // interface changed is picked up on the next start even though the running
    // client's types are already compiled (§10.14 trips for this run).
    var CACHE_DIR = Sys.getenv("QOREJS_DEVICE_CACHE", "");
    var cacheFile = CACHE_DIR
        ? CACHE_DIR + "/" + (host + "_" + port).replace(/[^A-Za-z0-9._-]/g, "_") + ".json"
        : "";
    function saveIface(f) {
        if (!cacheFile) return;
        try {
            if (!Fs.mkpath(CACHE_DIR)) throw new Error("cannot create " + CACHE_DIR);
            // write-then-rename: a crash mid-write must not leave a cache that
            // the next offline start would choke on.
            proxy.writeFile(cacheFile + ".tmp", JSON.stringify(
                { t: "iface", name: f.name, id: f.id, hash: f.hash, iface: f.iface }));
            Fs.remove(cacheFile);
            if (!Fs.move(cacheFile + ".tmp", cacheFile))
                throw new Error("cannot rename into " + cacheFile);
            // wasm: the cache dir is IDBFS — flush memory to IndexedDB.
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
    // wasm: the page can't see stdout, so a refused identity is reported to it
    // (WasmPage, wasm-only) — wui-wasm.html then asks for a pairing token. Both
    // phases: before the interface (fresh start, then exit) and after start()
    // (a cached offline start whose token the device turns down).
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
        // A frame start() is about to refuse must not be kept: the next offline
        // start would fail on it, with a good device too.
        if (f && f.t === "iface" && !proxy.frameError(f)) saveIface(f);
    }

    // Offline start needs a local app document: a device-served one (§10.3)
    // only exists once the device answers.
    var cached = appName ? loadIface() : null;

    // BLE: no default deadline — the link waits for a tap in the browser's
    // device chooser, which takes as long as it takes.
    var TIMEOUT = parseInt(Sys.getenv("QOREJS_CONNECT_TIMEOUT", BLE ? "0" : "10000"), 10);
    var deadline = null;

    // Lifetime: runRemoteState() calls tracker.disableAutoQuit() before this
    // script runs, so the loop lives for the app document's lifetime and quits
    // only on Qt.exit()/Qt.quit() — a dropped link must freeze the UI (§10.8),
    // not end the process. The example host this was promoted from stood the
    // same contract up with a 1-hour setInterval; the binary mode states it
    // directly (and stops waking an embedded target once an hour to do
    // nothing). exit() below is QCoreApplication::exit, independent of the
    // tracker, so the deadline and every early failure path still work.

    var ws = BLE ? BleLink : new WebSocket();
    var connected = false;      // did the socket ever come up? (see onEarlyClose)
    // Declared before start(): V4 rejects a read of a `var` that appears later
    // in the function ("used before its declaration"), hoisting notwithstanding.
    var srcDeadline = null;     // waiting for a device-served app document

    // Until the interface arrives there is nothing to render, so ANY early
    // transport outcome is fatal — but exactly one of them should be reported.
    // exit() is deferred, so a refused connect still delivers `closed` after
    // `error` (and vice versa): detach all three handlers before printing, or
    // the same failure prints twice, the second line blaming the wrong cause.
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
    // A close before the interface arrives is equally fatal, and is NOT always
    // preceded by an error: a device that refuses the upgrade, or dies during
    // the handshake, just closes. Without this the failure would surface only
    // as the connect deadline expiring, blaming a timeout for a refusal.
    // A refused connect ALSO lands here, and lands first (Qt emits `closed`
    // before `error`) — so the two cases are told apart by whether the socket
    // ever came up, not by which signal arrived: "closed before sending its
    // interface" would otherwise be the message for a device that isn't there.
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
        // Per-peer authorization identity (plans/021-remote-authz.md §2): an authz-
        // configured device WITHHOLDS its interface until it sees this, so send it
        // the moment the socket is up. Harmless on a non-authz device: it ignores
        // `hello` and has already pushed `iface`.
        //
        // Two credentials, because the device has two gates. QOREJS_REMOTE_TOKEN
        // is the ADMISSION secret and goes in the upgrade header; it is shared by
        // every peer, so it cannot also name one. QOREJS_REMOTE_PRINCIPAL_TOKEN is
        // this peer's IDENTITY and rides the hello. With only the former set the
        // device maps it to the "@" full-surface principal, which is the legacy
        // single-token deployment unchanged.
        ws.send(JSON.stringify({ t: "hello",
                                 token: Sys.getenv("QOREJS_REMOTE_PRINCIPAL_TOKEN") ||
                                        Sys.getenv("QOREJS_REMOTE_TOKEN") || "",
                                 proto: 1 }));
        // Offline start: the socket was not up when start() ran, so the log
        // filter goes out here — on every (re)connect, after the hello.
        if (cached && LOG_LEVEL)
            ws.send(JSON.stringify({ t: "logfilter", "default": LOG_LEVEL }));
    });

    // `offline`: f came from the cache and the socket is not open yet.
    function start(f, offline) {
        // 1) codegen the proxy module into a private import dir. The frame is
        //    the peer's: see frameError in device-proxy.js.
        var unusable = proxy.frameError(f);
        if (unusable) return fail("device sent an unusable interface: " + unusable);
        var name = f.name || "Device1";
        var source = proxy.generateType(name, f.iface, f.id);
        tmp = new QTemporaryDir();
        if (!tmp.isValid())
            return fail("cannot create a temp dir: " + tmp.errorString());
        proxy.writeModule(tmp.path(), [{ name: name, source: source }]);
        addImportPath(tmp.path());

        var dump = Sys.getenv("QOREJS_PROXY_DUMP");
        if (dump) proxy.writeModule(dump, [{ name: name, source: source }]);

        // 2) hand the live socket to the relay singleton BEFORE the app loads,
        //    reusing the connection we already made for the descriptor instead
        //    of opening a second one. Reaching a singleton from JS needs an importing
        //    document: load a throwaway one (same trick as runtime-setup.cpp's
        //    aliasQoreSingletons).
        var holderPath = tmp.path() + "/holder.qml";
        proxy.writeFile(holderPath,
            "import QtQml\nimport " + proxy.MODULE + "\nQtObject { property var r: Remote }\n");
        var hcomp = Qt.createComponent("file://" + holderPath);
        if (hcomp.status === 3 /* Error */)
            return fail("generated module failed to load: " + hcomp.errorString());
        var holder = hcomp.createObject(null);
        if (!holder) return fail("relay holder failed: " + hcomp.errorString());
        var remote = holder.r;
        holder.destroy();
        remote.adopt(ws, url, f.hash || "", !offline, opts);

        // 2b) the log channel (§6.4). The relay owns the socket from here, but a
        //     Qt signal has many slots — an extra ws.message handler picks the
        //     `log` frames out of the same stream, so device-remote.qml (copied
        //     verbatim into every generated module) stays transport-only and
        //     never learns about logging.
        ws.message.connect(onLogFrame);
        ws.message.connect(onErrorFrame);
        // wasm: link up/down to the page. A cookie checked at the upgrade
        // (the own page's identity) can expire while the link is up; the next
        // reconnect is then refused with a bare HTTP 401 — just a close here —
        // so the page probes /_qore/session itself on `disconnected`.
        if (typeof WasmPage !== "undefined") {
            ws.connected.connect(function () { WasmPage.notify("connected", ""); });
            ws.closed.connect(function () { WasmPage.notify("disconnected", ""); });
        }
        if (LOG_LEVEL && !offline)
            ws.send(JSON.stringify({ t: "logfilter", "default": LOG_LEVEL }));

        // 3) load the app document — `import Device` now resolves to the proxies.
        if (appName)
            return loadApp(qmlUrl(appName), appName);

        // 3b) no local document: ask the device for its own (§10.3). The files
        //     land in the SAME temp dir as the generated module, so relative
        //     imports and `import Device` resolve from one directory.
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
        // Under the WebAssembly in-page host the app is a Wui document and the
        // host installed its frame channel as the `WuiChannel` global
        // (app/qorejs/wasm/wui-in-page-channel.*); a Page must get it as an
        // INITIAL property (lib/wui/wui-page.h). Desktop never defines it.
        var hasChannel = (function () { return this; })().WuiChannel !== undefined;
        appRoot = hasChannel ? comp.createObject(null, { channel: WuiChannel })
                             : comp.createObject(null);
        if (!appRoot) return fail("createObject failed: " + comp.errorString());
    }

    // A plain basename: no directory separator (either slash — the device may be
    // another OS), no `..`, no leading dot, no NUL/control bytes, non-empty.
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
        // The device chose these NAMES, and this process writes them to disk —
        // so they are untrusted input, not a manifest. A device only ever sends
        // basenames (Fs.list of one directory), so anything else is either a
        // compromised peer or a bug; refuse the whole bundle rather than
        // sanitize it into something that still writes a file nobody asked for.
        var names = Object.keys(f.files || {});
        for (var i = 0; i < names.length; i++)
            if (!isSafeName(names[i]))
                return fail("device sent an unsafe file name: " + names[i]);
        if (!isSafeName(f.entry))
            return fail("device sent an unsafe entry name: " + f.entry);
        // A fresh subdir, not tmp itself: loading holder.qml cached tmp's listing
        // in the type loader, and Qt 6.12 trusts that cache — a file written
        // there afterwards fails as "File name case mismatch".
        var srcDir = tmp.path() + "/src";
        new QDir().mkpath(srcDir);
        for (var j = 0; j < names.length; j++)
            proxy.writeFile(srcDir + "/" + names[j], f.files[names[j]]);
        return loadApp("file://" + srcDir + "/" + f.entry, f.entry + " (from device)");
    }

    ws.sslErrors.connect(function (errs) { console.warn("TLS:", errs.join("; ")); });

    if (cached) {
        // Offline start: types from the cache, app up now, link second. Early
        // transport failures are not fatal here — the relay reports them as
        // Remote.connected === false / disconnected(), and the document decides
        // when to Remote.reconnect(). A device whose interface changed since
        // the cache was written trips the §10.14 guard on its first `iface`.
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
