// qorejs `--serve-web` host — embedded (qrc:/qorejs/serve-web-host.js), driven
// by runServeWeb() in remote-mode.cpp. Serves a Wui document (plans/wui.md) to
// browsers: each WebSocket connection gets its own `Session` — an isolated
// QQmlEngine on this thread and tracker — holding its own instance of the
// document, whose root `Page` mirrors its tree over the socket.
//
// The host never walks the document (a Session forbids it, and it does not
// need to): the socket goes in as the Page's `channel` initial property and the
// tree-sync runs in C++ inside the session engine (lib/wui/wui-sync.*). That is
// the screen seam's ttyDevice shape — the Wui plugin knows nothing about
// WebSockets — so this file is transport, auth and lifetime only.
//
//   GET  /                 the shell (lib/web/wui/index.html, from qrc) — also
//                          for a browser deep link to a client-routed path
//   GET  /_qore/wui.js     the DOM patcher (lib/web/wui.js)
//   WS   /wui              one session per browser tab (or, --broadcast, ONE
//                          document every connection shares)
//   /_qore/mod/<URI>/...  a loaded QML module's web/ folder (CliWeb's CSS)
//   /_qore/login|logout|session   browser login (remote-shared.js)
//   anything else          the --web-root directory, if given (stylesheets,
//                          images — Page { stylesheets: ["app.css"] })
//
// Session lifetime (plans/wui.md §9.13a): a session outlives its socket by a
// grace period (QOREJS_WEB_GRACE seconds, default 30; 0 ends it at once). The
// first frame names the session ({t:"session",id,resumed}); the tab keeps the
// id and reconnects with ?resume=<id> — the same principal within the grace
// period re-attaches to the SAME document (a full re-dump; the browser puts
// back half-typed drafts), anything else gets a fresh instance. A detached
// session still counts against QOREJS_MAX_SESSIONS.
//
// --broadcast (§9.6a): one document for every connection (a dashboard, a
// kiosk) — every viewer sees and drives the same state. Page.broadcast is
// true, Page.principal empty, Page.viewers counts the browsers.
//
// Same knobs as --serve-state: QOREJS_REMOTE_TOKEN / _TOKENS / _ACL make the
// app require a login; the principal reaches the document as Page.principal.
// QOREJS_TLS_CERT/_KEY for https; QOREJS_ALLOW_ORIGIN for a host reached by
// name; QOREJS_MAX_SESSIONS caps live engines.
//
// argv (set by runServeWeb): <app.qml> [host:port] [--web-root <dir>] [--broadcast]
// No async/await (V4, quirk #2).
var { HttpServer } = require('qore:httpserver');
var shared = require(':/qorejs/remote-shared.js');

function fail(msg) { print(msg); exit(1); }    // exit is deferred: callers return

var WEB_ASSETS = ":/qorejs/web";

function main() {
    // --- args ---
    var pos = [], webRoot = "", broadcast = false;
    for (var ai = 1; ai < argv.length; ai++) {
        if (argv[ai] === "--web-root") {
            webRoot = argv[++ai] || "";
            if (!webRoot) return fail("--web-root requires a directory");
        } else if (argv[ai] === "--broadcast") {
            broadcast = true;
        } else {
            pos.push(argv[ai]);
        }
    }
    var qmlName = pos[0] || "";
    if (!qmlName) return fail("usage: qorejs --serve-web <app.qml> [host:port] [--web-root <dir>] [--broadcast]");
    var graceEnv = Sys.getenv("QOREJS_WEB_GRACE");
    var graceS = graceEnv === "" ? 30 : Number(graceEnv);
    if (!(graceS >= 0)) return fail("QOREJS_WEB_GRACE must be a number of seconds");
    var bind = pos[1] || "0.0.0.0:4242";
    var colon = bind.lastIndexOf(":");
    var host = (colon >= 0) ? bind.slice(0, colon) : "0.0.0.0";
    var port = parseInt((colon >= 0) ? bind.slice(colon + 1) : bind, 10);
    if (isNaN(port) || port < 0 || port > 65535)
        return fail("invalid host:port '" + bind + "'");
    if (webRoot) {
        webRoot = new QFileInfo(webRoot).absoluteFilePath();
        if (!new QFileInfo(webRoot).isDir())
            return fail("web root is not a directory: " + webRoot);
    }

    var abs = (qmlName.charAt(0) === "/") ? qmlName : new QDir(qmlName).absolutePath();
    var docUrl = "file://" + abs;

    function stamp() { return new Date().toISOString().slice(11, 23); }
    function log() { print(stamp(), Array.prototype.join.call(arguments, " ")); }

    // --- credentials ---
    var principalSet = shared.loadPrincipals(function (why) { log("⚠", why); });
    if (principalSet.error) return fail(principalSet.error);
    var sessions = shared.webSessions(principalSet);
    var legacyToken = !!Sys.getenv("QOREJS_REMOTE_TOKEN");

    // --- fail fast: does the document even compile? (A QQmlComponent is
    // engine-bound, so each connection compiles it again in its own engine.)
    var probe = new Session();
    if (!probe.valid) return fail("cannot start: " + probe.errorString);
    if (!probe.compile(docUrl)) return fail("could not load " + qmlName + ": " + probe.errorString);
    probe.destroy();

    // One process-global LogCore, one engine per browser: stamp records with
    // the session that emitted them (the screen seam's reasoning, serve-host.js).
    Log.trackOrigins(true);

    var server = new HttpServer();
    var globals = (function () { return this; })();     // quirk #32
    globals.__wuiServer = server;                        // outlive main() (GcPin aside)

    var live = [];         // entries — a Session is GC-owned; hold every one
    var seq = 0;

    function teardown(entry, why) {
        var i = live.indexOf(entry);
        if (i < 0) return;                               // already gone (both paths fired)
        live.splice(i, 1);
        if (entry.grace) { clearTimeout(entry.grace); entry.grace = null; }
        entry.session.destroy();
        if (entry.ws) { try { entry.ws.close(1000, "session ended"); } catch (e) {} }
        log("▼", entry.name, "ended (" + why + ") —", live.length, "live");
    }

    // The socket went away. The document waits for the tab to come back.
    function detach(entry, ws) {
        if (entry.ws !== ws) return;                     // an older socket of a resumed entry
        entry.ws = null;
        if (live.indexOf(entry) < 0) return;
        if (!(graceS > 0)) { teardown(entry, "browser gone"); return; }
        log("◌", entry.name, "detached — kept " + graceS + " s for a reconnect");
        entry.grace = setTimeout(function () { teardown(entry, "no reconnect"); }, graceS * 1000);
    }

    function attach(entry, ws, resumed) {
        if (entry.grace) { clearTimeout(entry.grace); entry.grace = null; }
        entry.ws = ws;
        // The session id goes first: the tab stores it for a reconnect.
        ws.send(JSON.stringify({ t: "session", id: entry.id, resumed: resumed }));
        ws.closed.connect(function () { detach(entry, ws); });
    }

    function identify(ws) {
        // Who is this? A browser by its session cookie (the upgrade gate has
        // already checked it; the gate and this handler share only the socket,
        // so read it again — plans/wui.md §9.9a gap 2). A non-browser peer that
        // passed the gate with the legacy bearer token is the full-surface "@".
        // Wui has no `hello`: a peer the gate let through with no identity on a
        // credentialed host (an Origin-less peer on a per-principal host) is
        // refused here. Returns the principal, or null.
        if (!sessions.enabled) return "";
        var h = shared.lowerHeaders(ws.requestHeaders());
        var entry = shared.browserOriginOk(h) ? sessions.verify(h["cookie"]) : null;
        if (!entry && !h["origin"] && legacyToken) entry = { principal: "@" };
        return entry ? entry.principal : null;
    }

    // --- broadcast: one document, every connection a viewer -------------------
    var shared1 = null, watching = 0;
    if (broadcast) {
        var sb = new Session();
        if (!sb.valid) return fail("cannot start: " + sb.errorString);
        sb.origin = "shared";
        if (!sb.load(docUrl, { broadcast: true }))
            return fail("could not load " + qmlName + ": " + sb.errorString);
        if (sb.get("tag") !== "page")
            return fail(qmlName + " is not rooted in a Wui Page — nothing to render");
        shared1 = sb;
        globals.__wuiShared = sb;
    }

    server.ws('/wui', function (ws) {
        var principal = identify(ws);
        if (principal === null) {
            log("✋ refused: no identity");
            try { ws.close(4001, "unauthorized"); } catch (e) {}
            return;
        }

        if (shared1) {
            watching++;
            shared1.set("channel", ws);
            log("▲ viewer from", ws.peerAddress(), principal ? "as " + principal : "", "—",
                watching, "connected");
            ws.closed.connect(function () { log("▼ viewer left —", --watching, "connected"); });
            return;
        }

        // A tab coming back within the grace period: same principal, same
        // document. One socket per document at a time — if the session still
        // LOOKS attached, either its socket is dead and the server has not
        // noticed (a wifi blip: TCP has no idea yet) or this is a duplicated
        // tab (it copied sessionStorage, id included). A ping tells them apart:
        // a live duplicate answers and gets its own instance; silence means the
        // old socket is gone, and the newcomer takes over.
        var m = /[?&]resume=([0-9a-f]{32})(?:&|$)/.exec(ws.url());
        var back = m ? live.filter(function (x) { return x.id === m[1]; })[0] : null;
        if (back && back.principal === principal) {
            if (!back.ws) return resume(back, ws, "resumed");
            var old = back.ws, answered = false, gone = false;
            var onPong = function () { answered = true; };
            old.pong.connect(onPong);
            ws.closed.connect(function () { gone = true; });
            try { old.ping(""); } catch (x) { answered = false; }
            setTimeout(function () {
                try { old.pong.disconnect(onPong); } catch (x) {}
                if (gone) return;
                if (live.indexOf(back) < 0 || answered) return fresh(ws, principal);
                if (back.ws === old) {
                    back.ws = null;
                    try { old.close(4002, "continued elsewhere"); } catch (x) {}
                }
                if (back.ws) return fresh(ws, principal);
                resume(back, ws, "taken over (the old socket was silent)");
            }, 1000);
            return;
        }
        fresh(ws, principal);
    });

    function resume(entry, ws, how) {
        attach(entry, ws, true);
        entry.session.set("channel", ws);
        log("▲", entry.name, how, "from", ws.peerAddress(), "—", live.length, "live");
    }

    function fresh(ws, principal) {
        var s = new Session();
        if (!s.valid) {                                   // QOREJS_MAX_SESSIONS
            log("✋ refused:", s.errorString);
            try { ws.close(1013, "busy"); } catch (e) {}
            return;
        }
        var name = "w" + (++seq);
        s.origin = name;
        var e = { session: s, ws: null, name: name, principal: principal, grace: null,
                  id: Bytes.toHex(Crypto.randomBytes(16)) };
        attach(e, ws, false);
        // `channel` MUST be an initial property: the Page starts syncing once
        // it is complete, so a later set would race the first dump.
        if (!s.load(docUrl, { channel: ws, principal: principal })) {
            log("could not load", qmlName, ":", s.errorString);
            s.destroy();
            e.ws = null;
            try { ws.close(1011, "load failed"); } catch (x) {}
            return;
        }
        if (s.get("tag") !== "page") {
            log("✋", qmlName, "is not rooted in a Wui Page — nothing to render");
            s.destroy();
            e.ws = null;
            try { ws.close(1011, "not a Wui document"); } catch (x) {}
            return;
        }
        live.push(e);
        log("▲", name, "connected from", ws.peerAddress(),
            principal ? "as " + principal : "", "—", live.length, "live");
        // The Page closes the socket itself after repeated protocol violations
        // (§9.9b rule 6): no grace for that.
        s.on("refused", function () { teardown(e, "policy violation"); });
    }

    shared.installAuth(server, function (why) { log("✋", why); }, sessions);
    shared.installWebLogin(server, sessions, log);

    var shell = (function () {
        var f = new QFile(WEB_ASSETS + "/wui/index.html");
        if (!f.open(QIODevice.ReadOnly)) return "";
        var t = String(f.readAll());
        f.close();
        return t;
    })();
    // Static mounts are checked newest first: the web root goes on first so the
    // built-in /_qore/ assets shadow a same-named directory in it.
    if (webRoot) server.serveStatic(webRoot, "/");
    // A deep link to a client-routed path (Router { mode: Router.Path }) gets
    // the shell; the Router reads the path from the address bar.
    server.serveStatic(WEB_ASSETS + "/wui", "/", "index.html");
    server.serveStatic(WEB_ASSETS, "/_qore/");
    // Module-provided assets (plans/wui.md §9.14): a QML module that ships a
    // `web/` folder in its resources (qt_add_qml_module RESOURCES web/...)
    // has it served at /_qore/mod/<URI as a path>/ — CliWeb's stylesheet is
    // /_qore/mod/CliWeb/cli.css. Only that folder is mounted, never the
    // module's QML. A plugin's resources exist once it is loaded, which the
    // startup compile above did for every module the document imports.
    var mods = moduleWebDirs(":/qt/qml");
    mods.forEach(function (m) { server.serveStatic(m.dir, "/_qore/mod/" + m.uri + "/"); });
    if (mods.length) log("module assets:", mods.map(function (m) { return m.uri; }).join(", "));
    server.get("/", function () {
        return { status: 200, type: "text/html; charset=utf-8",
                 headers: { "Cache-Control": "no-cache" }, body: shell };
    });

    var listener = shared.listenOn(server, host, port);
    if (!listener.port || listener.port < 0)
        return fail("listen failed on " + host + ":" + port +
                    " (address unavailable, port in use, or bad cert/key)");
    sessions.setListener(listener.port, listener.scheme === "wss");
    print("serving " + qmlName + " on " + host + ":" + listener.port +
          " (" + listener.scheme + ")" + (broadcast ? ", broadcast" : "") + " — waiting for browsers");
    print("web: " + (listener.scheme === "wss" ? "https" : "http") + "://" +
          (host === "0.0.0.0" ? "<this-host>" : host) + ":" + listener.port + "/" +
          (sessions.enabled ? " (login required)" : "") +
          (webRoot ? " — assets from " + webRoot : ""));
    if (sessions.enabled && listener.scheme !== "wss")
        log("⚠ browser login over plain http — the token and the session cookie cross",
            "the network in the clear (set QOREJS_TLS_CERT/_KEY for https)");
}

// Every module directory under `root` (it has a qmldir) that carries a web/
// folder -> { uri: "Qore/Network", dir: ":/qt/qml/Qore/Network/web" }.
function moduleWebDirs(root) {
    var out = [];
    (function walk(dir, rel, depth) {
        if (depth > 6) return;
        var d = new QDir(dir);
        var names = d.entryList();
        if (rel && names.indexOf("qmldir") >= 0 && names.indexOf("web") >= 0 &&
            new QFileInfo(dir + "/web").isDir())
            out.push({ uri: rel, dir: dir + "/web" });
        names.forEach(function (n) {
            if (n === "." || n === ".." || n === "web") return;
            if (new QFileInfo(dir + "/" + n).isDir()) walk(dir + "/" + n, rel ? rel + "/" + n : n, depth + 1);
        });
    })(root, "", 0);
    return out;
}

main();
