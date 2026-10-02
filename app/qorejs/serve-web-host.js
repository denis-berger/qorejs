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
//   GET  /                 the shell (lib/web/wui/index.html, from qrc)
//   GET  /_qore/wui.js     the DOM patcher (lib/web/wui.js)
//   WS   /wui              one session per connection
//   /_qore/login|logout|session   browser login (remote-shared.js)
//   anything else          the --web-root directory, if given (stylesheets,
//                          images — Page { stylesheets: ["app.css"] })
//
// Same knobs as --serve-state: QOREJS_REMOTE_TOKEN / _TOKENS / _ACL make the
// app require a login; the principal reaches the document as Page.principal.
// QOREJS_TLS_CERT/_KEY for https; QOREJS_ALLOW_ORIGIN for a host reached by
// name; QOREJS_MAX_SESSIONS caps live engines.
//
// argv (set by runServeWeb): <app.qml> [host:port] [--web-root <dir>]
// No async/await (V4, quirk #2).
var { HttpServer } = require('qore:httpserver');
var shared = require(':/qorejs/remote-shared.js');

function fail(msg) { print(msg); exit(1); }    // exit is deferred: callers return

var WEB_ASSETS = ":/qorejs/web";

function main() {
    // --- args ---
    var pos = [], webRoot = "";
    for (var ai = 1; ai < argv.length; ai++) {
        if (argv[ai] === "--web-root") {
            webRoot = argv[++ai] || "";
            if (!webRoot) return fail("--web-root requires a directory");
        } else {
            pos.push(argv[ai]);
        }
    }
    var qmlName = pos[0] || "";
    if (!qmlName) return fail("usage: qorejs --serve-web <app.qml> [host:port] [--web-root <dir>]");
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

    var live = [];         // {session, ws} — a Session is GC-owned; hold every one
    var seq = 0;

    function teardown(entry, why) {
        var i = live.indexOf(entry);
        if (i < 0) return;                               // already gone (both paths fired)
        live.splice(i, 1);
        entry.session.destroy();
        try { entry.ws.close(1000, "session ended"); } catch (e) {}
        log("▼", entry.name, "ended (" + why + ") —", live.length, "live");
    }

    server.ws('/wui', function (ws) {
        // Who is this? A browser by its session cookie (the upgrade gate has
        // already checked it; the gate and this handler share only the socket,
        // so read it again — plans/wui.md §9.9a gap 2). A non-browser peer that
        // passed the gate with the legacy bearer token is the full-surface "@".
        // Wui has no `hello`: a peer the gate let through with no identity on a
        // credentialed host (an Origin-less peer on a per-principal host) is
        // refused here.
        var principal = "";
        if (sessions.enabled) {
            var h = shared.lowerHeaders(ws.requestHeaders());
            var entry = shared.browserOriginOk(h) ? sessions.verify(h["cookie"]) : null;
            if (!entry && !h["origin"] && legacyToken) entry = { principal: "@" };
            if (!entry) {
                log("✋ refused: no identity");
                try { ws.close(4001, "unauthorized"); } catch (e) {}
                return;
            }
            principal = entry.principal;
        }

        var s = new Session();
        if (!s.valid) {                                   // QOREJS_MAX_SESSIONS
            log("✋ refused:", s.errorString);
            try { ws.close(1013, "busy"); } catch (e) {}
            return;
        }
        var name = "w" + (++seq);
        s.origin = name;
        // `channel` MUST be an initial property: the Page starts syncing once
        // it is complete, so a later set would race the first dump.
        if (!s.load(docUrl, { channel: ws, principal: principal })) {
            log("could not load", qmlName, ":", s.errorString);
            s.destroy();
            try { ws.close(1011, "load failed"); } catch (e) {}
            return;
        }
        if (s.get("tag") !== "page") {
            log("✋", qmlName, "is not rooted in a Wui Page — nothing to render");
            s.destroy();
            try { ws.close(1011, "not a Wui document"); } catch (e) {}
            return;
        }
        var e = { session: s, ws: ws, name: name };
        live.push(e);
        log("▲", name, "connected from", ws.peerAddress(),
            principal ? "as " + principal : "", "—", live.length, "live");
        ws.closed.connect(function () { teardown(e, "browser gone"); });
        // The Page reports its channel closing — and closes it itself after
        // repeated protocol violations (§9.9b rule 6).
        s.on("closed", function () { teardown(e, "closed"); });
    });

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
    server.serveStatic(WEB_ASSETS, "/_qore/");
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
          " (" + listener.scheme + ") — waiting for browsers");
    print("web: " + (listener.scheme === "wss" ? "https" : "http") + "://" +
          (host === "0.0.0.0" ? "<this-host>" : host) + ":" + listener.port + "/" +
          (sessions.enabled ? " (login required)" : "") +
          (webRoot ? " — assets from " + webRoot : ""));
    if (sessions.enabled && listener.scheme !== "wss")
        log("⚠ browser login over plain http — the token and the session cookie cross",
            "the network in the clear (set QOREJS_TLS_CERT/_KEY for https)");
}

main();
