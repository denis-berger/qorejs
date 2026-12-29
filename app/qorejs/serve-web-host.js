// The `--serve-web` host: serves a Wui document to browsers. Every tab gets a Session with its own
// instance of the document, whose Page sends itself over the socket (lib/wui/wui-sync.*). Transport,
// login and lifetime are here. Started by runServeWeb() in remote-mode.cpp. Paths, options and
// settings: docs/wui/README.md, docs/wui/deploy.md.
//
// - A session outlives its socket by QOREJS_WEB_GRACE seconds. A tab that comes back with
//   ?resume=<id> and the same principal gets its document again (plans/020-wui.md §9.13a).
// - A page comes with the document in it (§9.13b): from a new session or, on a reload, the tab's
//   own, whose id is in a cookie for 10 s. The socket then resumes that session. It costs an engine
//   per page, hence the budget below.
// - A Tui Screen gets a page around it, web-screen.qml (plans/035-tui-in-browser.md §5).
// - --broadcast: one document for everybody (§9.6a). --shared-state: one behind the documents of
//   the tabs (plans/033-wui-web-app.md §5.2).
var { HttpServer } = require('qore:httpserver');
var shared = require(':/qorejs/remote-shared.js');
var publisher = require(':/qorejs/state-publisher.js');
var proxy = require(':/qorejs/device-proxy.js');

function fail(msg) { print(msg); exit(1); }    // exit is deferred: callers return

var WEB_ASSETS = ":/qorejs/web";
var SCREEN_PAGE = "qrc:/qorejs/web-screen.qml";
var ENDED = 4003;                              // wui.js: "ended", no reconnect

function main() {
    var pos = [], webRoot = "", broadcast = false, ssr = true, deviceName = "", stateName = "";
    for (var ai = 1; ai < argv.length; ai++) {
        if (argv[ai] === "--web-root") {
            webRoot = argv[++ai] || "";
            if (!webRoot) return fail("--web-root requires a directory");
        } else if (argv[ai] === "--device") {
            deviceName = argv[++ai] || "";
            if (!deviceName) return fail("--device requires a document");
        } else if (argv[ai] === "--shared-state") {
            stateName = argv[++ai] || "";
            if (!stateName) return fail("--shared-state requires a document");
        } else if (argv[ai] === "--broadcast") {
            broadcast = true;
        } else if (argv[ai] === "--no-ssr") {
            ssr = false;
        } else {
            pos.push(argv[ai]);
        }
    }
    var qmlName = pos[0] || "";
    if (!qmlName) return fail("usage: qorejs --serve-web <app.qml> [host:port] [--web-root <dir>] [--device <doc.qml> | --shared-state <doc.qml>] [--broadcast] [--no-ssr]");
    if (deviceName && stateName)
        return fail("--device and --shared-state exclude each other: one instance per tab, or one for all");
    var graceEnv = Sys.getenv("QOREJS_WEB_GRACE");
    var graceS = graceEnv === "" ? 30 : Number(graceEnv);
    if (!(graceS >= 0)) return fail("QOREJS_WEB_GRACE must be a number of seconds");
    // A server-rendered session waits this long for the page's socket.
    var pickupS = 10;
    // Sessions rendered for a page whose socket has not come yet, per peer and in all: at most half
    // of the engines, so that sockets find room. Beyond that the empty shell, which works too.
    var maxSessionsEnv = parseInt(Sys.getenv("QOREJS_MAX_SESSIONS"), 10);
    var renderBudget = Math.floor((maxSessionsEnv >= 0 ? maxSessionsEnv : 16) / 2);
    var renderPerPeer = 4;
    var addr = shared.parseBind(pos[1] || "0.0.0.0:4242");
    if (!addr) return fail("invalid host:port '" + pos[1] + "'");
    var host = addr.host, port = addr.port;
    var badProxy = shared.proxyError(true);
    if (badProxy) return fail(badProxy);
    if (webRoot) {
        webRoot = new QFileInfo(webRoot).absoluteFilePath();
        if (!new QFileInfo(webRoot).isDir())
            return fail("web root is not a directory: " + webRoot);
    }

    var docUrl = shared.docUrl(qmlName);

    // The module behind `import State`. --device: an instance in the engine of every tab, bridged
    // without a socket. --shared-state: one for all, in this engine (share() in state-publisher.js).
    var stateModule = null;
    if (deviceName || stateName) {
        stateModule = deviceName ? makeDeviceModule(deviceName)
                                 : publisher.share(shared.docUrl(stateName), stateName, { log: log });
        if (stateModule.error) return fail(stateModule.error);
    }
    // Before load(): the module resolves when the document is compiled. Returns the
    // session as a peer of the shared state, for leaveState() when it is gone; or null.
    function giveState(s) {
        if (!stateModule) return null;
        if (stateModule.join) return stateModule.join(s);
        s.addImportPath(stateModule.root);
        return null;
    }
    function leaveState(peer) { if (peer) stateModule.leave(peer); }

    // Resolves when a document has its answers from the shared state, or after `limit` ms: true if
    // it had asked for anything. A call, its answer and each `.then()` behind it take a turn of the
    // event loop, so it is done after some turns without news.
    var QUIET_TURNS = 10;
    function whenAnswered(peer, limit) {
        return new Promise(function (resolve) {
            var before = peer.asked, open = peer.asked - peer.answered;
            var seen = 0, quiet = 0, late = false;
            var timer = setTimeout(function () { late = true; }, limit);
            (function look() {
                var now = peer.asked + peer.answered, waits = peer.asked > peer.answered;
                quiet = waits || now !== seen ? 0 : quiet + 1;
                seen = now;
                if (!late && !peer.closed && quiet < QUIET_TURNS)
                    return setTimeout(look, waits ? 2 : 0);
                clearTimeout(timer);
                resolve(open > 0 || peer.asked > before);
            })();
        });
    }

    function stamp() { return new Date().toISOString().slice(11, 23); }
    function log() { print(stamp(), Array.prototype.join.call(arguments, " ")); }

    var principalSet = shared.loadPrincipals(function (why) { log("⚠", why); });
    if (principalSet.error) return fail(principalSet.error);
    var sessions = shared.proxyLogins() || shared.webSessions(principalSet);
    var legacyToken = !!Sys.getenv("QOREJS_REMOTE_TOKEN");

    // Does the document compile at all? Every session does it again: a component has one engine.
    var probe = new Session();
    if (!probe.valid) return fail("cannot start: " + probe.errorString);
    if (stateModule) probe.addImportPath(stateModule.root);
    if (!probe.compile(docUrl)) return fail("could not load " + qmlName + ": " + probe.errorString);
    var isScreen = probe.rootHas(docUrl, "ttyDevice");
    var wantsPrincipal = isScreen && probe.rootHas(docUrl, "principal");
    probe.destroy();
    if (isScreen && broadcast)
        return fail("--broadcast is not for a terminal: " + qmlName + " is a Screen, and each browser has its own size");

    // Records name the session they come from.
    Log.trackOrigins(true);

    var server = new HttpServer();
    shared.limitServer(server);
    var globals = (function () { return this; })();     // quirk #32
    globals.__wuiServer = server;                        // outlive main() (GcPin aside)
    globals.__wuiState = stateModule;

    var live = [];         // entries — a Session is GC-owned; hold every one
    var seq = 0;

    function teardown(entry, why, code) {
        var i = live.indexOf(entry);
        if (i < 0) return;                               // already gone (both paths fired)
        live.splice(i, 1);
        if (entry.grace) { clearTimeout(entry.grace); entry.grace = null; }
        entry.session.destroy();
        leaveState(entry.statePeer);
        if (entry.ws) { try { entry.ws.close(code || 1000, "session ended"); } catch (e) {} }
        log("▼", entry.name, "ended (" + why + ") —", live.length, "live" +
            (stateModule && stateModule.published
                ? ", " + stateModule.published.peers.length + " on " + stateName : ""));
    }

    // The page around a Screen, in place of the document itself. Returns what went wrong.
    function loadScreen(e, props) {
        var s = e.session, over = false;
        // From the event loop: it may quit while it loads, when `e` is not in `live` yet.
        function end(why) {
            if (over) return;
            over = true;
            setTimeout(function () { teardown(e, why, ENDED); }, 0);
        }
        s.quitRequested.connect(function (code) { end(code ? "Qt.exit(" + code + ")" : "Qt.quit()"); });
        s.rootDir = new QFileInfo(qmlName).absolutePath();
        props.document = docUrl;
        props.title = new QFileInfo(qmlName).fileName().replace(/\.qml$/i, "");
        if (wantsPrincipal) props.values = { principal: e.principal };
        if (!s.load(SCREEN_PAGE, props)) return s.errorString;
        s.on("ended", end);
        return s.get("problem");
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
        entry.unclaimed = "";                            // off the SSR budget for good
        // The session id goes first: the tab stores it for a reconnect.
        ws.send(JSON.stringify({ t: "session", id: entry.id, resumed: resumed }));
        ws.closed.connect(function () { detach(entry, ws); });
    }

    function identify(ws) {
        // The principal, or null. The upgrade gate has checked the cookie but passes nothing on.
        // Who is no browser and came in with the bearer token is "@". There is no `hello` here: a
        // peer the gate let through without an identity is refused.
        if (!sessions.enabled) return "";
        var h = shared.lowerHeaders(ws.requestHeaders());
        var entry = shared.browserOriginOk(h) ? sessions.whoIs(ws.peerAddress(), h) : null;
        if (!entry && !h["origin"] && legacyToken) entry = { principal: "@" };
        return entry ? entry.principal : null;
    }

    // --- broadcast: one document, every connection a viewer -------------------
    var shared1 = null, sharedPeer = null, watching = 0;
    if (broadcast) {
        var sb = new Session();
        if (!sb.valid) return fail("cannot start: " + sb.errorString);
        sb.origin = "shared";
        sharedPeer = giveState(sb);
        if (!sb.load(docUrl, { broadcast: true }))
            return fail("could not load " + qmlName + ": " + sb.errorString);
        if (sb.get("tag") !== "page")
            return fail(qmlName + " is not rooted in a Wui Page — nothing to render");
        shared1 = sb;
        globals.__wuiShared = sb;
        var sharedId = Bytes.toHex(Crypto.randomBytes(16));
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
            // With the id, a tab that comes back or has a rendered page keeps its elements.
            var bm = /[?&]resume=([0-9a-f]{32})(?:&|$)/.exec(ws.url());
            ws.send(JSON.stringify({ t: "session", id: sharedId, resumed: !!bm && bm[1] === sharedId }));
            shared1.set("channel", ws);
            log("▲ viewer from", shared.socketAddress(ws), principal ? "as " + principal : "", "—",
                watching, "connected");
            ws.closed.connect(function () { log("▼ viewer left —", --watching, "connected"); });
            return;
        }

        // A tab that comes back. If its session still has a socket, either that one is dead and the
        // server does not know yet, or this is a duplicate of the tab, with a copy of the id. A ping
        // tells: if it is answered, the newcomer gets a document of its own.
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
        log("▲", entry.name, how, "from", shared.socketAddress(ws), "—", live.length, "live");
    }

    // The web/ folders of the modules, filled below, before anybody connects.
    var mods = [];
    // Warns, once per file, of a script that V4 cannot parse: browsers can, a native client could
    // not (docs/wui/spec.md §3.2). `new Function` parses without running anything.
    var floorChecked = {};
    function checkScriptFloor(s) {
        if (Sys.getenv("QOREJS_WUI_FLOOR") === "off") return;
        s.invoke("clientScripts", []).forEach(function (u) {
            u = String(u);
            if (floorChecked[u]) return;
            floorChecked[u] = true;
            var path = null;
            if (u.indexOf("/_qore/mod/") === 0) {
                var rest = u.slice("/_qore/mod/".length);
                mods.some(function (m) {
                    if (rest.indexOf(m.uri + "/") === 0) {
                        path = m.dir + "/" + rest.slice(m.uri.length + 1);
                        return true;
                    }
                    return false;
                });
            } else if (webRoot) {
                path = webRoot + "/" + u.replace(/^\/+/, "");
            }
            if (!path) return;              // not on disk here (qrc, remote): nothing to check
            var f = new QFile(path);
            if (!f.open(QIODevice.ReadOnly)) return;
            var src = String(f.readAll());
            f.close();
            try { new Function(src); }
            catch (err) {
                log("⚠ client script '" + u + "' is outside the language floor" +
                    " (docs/wui/spec.md §3.2) — fine for browsers, but a native client" +
                    " cannot load it (" + String(err.message).split("\n")[0] +
                    "); QOREJS_WUI_FLOOR=off silences this");
            }
        });
    }

    // Clipboard, notifications and position work only over https or on localhost. Said once, with
    // the first instance of the document: which elements it has is not known before.
    var CAPABILITY_SCRIPT = "/_qore/mod/Wui/capabilities.js";
    var capabilitiesWarned = false;
    var secure = false;                     // pages come over https; known once listening
    function checkCapabilities(s) {
        if (capabilitiesWarned || secure) return;
        if (shared.isLoopback(host) && !shared.publicUrl()) return;
        var uses = s.invoke("clientScripts", []).some(function (u) { return String(u) === CAPABILITY_SCRIPT; });
        if (!uses) return;
        capabilitiesWarned = true;
        log("⚠ " + qmlName + " uses capability elements (Clipboard, …): browsers allow them only" +
            " over https or on localhost — over http they report unavailable/insecure." +
            " Serve https with QOREJS_TLS_CERT + QOREJS_TLS_KEY (qorejs-ca makes a private CA)");
    }

    // A new instance of the document, for a socket, or without one for a page. Returns the entry, or
    // { error, code, why }.
    function createEntry(principal, ws) {
        var s = new Session();
        if (!s.valid) return { error: s.errorString, code: 1013, why: "busy" };   // QOREJS_MAX_SESSIONS
        var name = "w" + (++seq);
        s.origin = name;
        var e = { session: s, ws: null, name: name, principal: principal, grace: null,
                  id: Bytes.toHex(Crypto.randomBytes(16)) };
        e.statePeer = giveState(s);
        if (ws) attach(e, ws, false);
        // Initial: the Page starts to send as soon as it is complete.
        var props = { principal: principal };
        if (ws) props.channel = ws;
        var err = isScreen ? loadScreen(e, props) : s.load(docUrl, props) ? "" : s.errorString;
        if (err) {
            s.destroy();
            leaveState(e.statePeer);
            e.ws = null;
            return { error: "could not load " + qmlName + ": " + err, code: 1011, why: "load failed" };
        }
        if (s.get("tag") !== "page") {
            s.destroy();
            leaveState(e.statePeer);
            e.ws = null;
            return { error: qmlName + " is not rooted in a Wui Page — nothing to render",
                     code: 1011, why: "not a Wui document" };
        }
        checkScriptFloor(s);
        checkCapabilities(s);
        live.push(e);
        // The Page has closed the socket for repeated violations (§9.9b rule 6): no grace period.
        s.on("refused", function () { teardown(e, "policy violation"); });
        return e;
    }

    function fresh(ws, principal) {
        var e = createEntry(principal, ws);
        if (e.error) {
            log("✋", e.error);
            try { ws.close(e.code, e.why); } catch (x) {}
            return;
        }
        log("▲", e.name, "connected from", shared.socketAddress(ws),
            principal ? "as " + principal : "", "—", live.length, "live");
    }

    // --- server-side first paint (§9.13b) ------------------------------------
    var shellParts = null;          // the shell cut at its splice points (below)
    var cookieSuffix = "";          // "_<port>", once listening

    function cookieOf(h, name) {
        var parts = String(h["cookie"] || "").split(";");
        for (var i = 0; i < parts.length; i++) {
            var p = parts[i].trim(), eq = p.indexOf("=");
            if (eq > 0 && p.slice(0, eq) === name) return p.slice(eq + 1);
        }
        return "";
    }

    // Only the page load of a browser is worth an engine: not a fetch, a prefetch, a HEAD, or curl
    // with its Accept */*.
    function isNavigation(req, h) {
        if (req.method !== "GET") return false;
        if (/prefetch/i.test(String(h["sec-purpose"] || h["purpose"] || ""))) return false;
        if (h["sec-fetch-mode"] !== undefined) return h["sec-fetch-mode"] === "navigate";
        return /\btext\/html\b/i.test(String(h["accept"] || ""));
    }

    // The session a page request is rendered from, or null (empty shell).
    function sessionFor(req, h) {
        var peer = shared.clientAddress(req.remoteAddress, h);
        if (!shared.trustedHost(h)) return null;      // DNS rebinding: no document in the page
        var principal = "";
        if (sessions.enabled) {
            // A navigation carries no Origin; one that does must be acceptable.
            var who = shared.browserOriginOk(h) || !h["origin"] ? sessions.whoIs(req.remoteAddress, h) : null;
            if (!who) return null;                    // the login form, in the empty shell
            principal = who.principal;
        }
        if (broadcast) return { session: shared1, id: sharedId, name: "shared", statePeer: sharedPeer };
        // A reload: the tab left its id behind on pagehide.
        var rid = cookieOf(h, "wui_resume" + cookieSuffix);
        if (/^[0-9a-f]{32}$/.test(rid)) {
            var back = live.filter(function (x) { return x.id === rid; })[0];
            if (back && back.principal === principal) {
                if (!back.ws) {
                    if (back.grace) clearTimeout(back.grace);
                    back.grace = setTimeout(function () { teardown(back, "page never connected"); },
                                            pickupS * 1000);
                }
                log("◇", back.name, "rendered again (a reload)");
                return back;
            }
        }
        var waiting = live.filter(function (x) { return x.unclaimed; });
        if (waiting.length >= renderBudget
            || waiting.filter(function (x) { return x.unclaimed === peer; }).length >= renderPerPeer) {
            log("◇ no server render: unclaimed renders at the budget (" + waiting.length + " waiting)");
            return null;
        }
        var e = createEntry(principal, null);
        if (e.error) { log("◇ no server render:", e.error); return null; }
        e.unclaimed = peer || "?";
        e.grace = setTimeout(function () { teardown(e, "page never connected"); }, pickupS * 1000);
        log("◇", e.name, "rendered", principal ? "for " + principal : "", "—", live.length, "live");
        return e;
    }

    function pathOf(req) {
        return String(req.url || "/").replace(/^[a-z][a-z0-9+.-]*:\/\/[^/]*/i, "") || "/";
    }

    // What a page request waits for the shared state, in ms.
    var ANSWER_LIMIT = 200;

    function render(entry, where) {
        var r = entry.session.invoke("render", where);
        return r && typeof r.html === "string" ? r : null;
    }

    // The answer to a page request, or a Promise of it.
    function page(req) {
        var h = shared.lowerHeaders(req.headers);
        var headers = { "Cache-Control": "no-store" };
        // No login form here: the web server has let somebody through that it does not
        // know, or this request went around it.
        if (sessions.byProxy && !sessions.whoIs(req.remoteAddress, h)) {
            log("✋ refused:", sessions.refusal(req.remoteAddress, h));
            return { status: 403, type: "text/plain; charset=utf-8", headers: headers, body: "Not authorized.\n" };
        }
        if (cookieOf(h, "wui_resume" + cookieSuffix))   // spent: a later tab must not reuse it
            headers["Set-Cookie"] = "wui_resume" + cookieSuffix + "=; Path=/; Max-Age=0; SameSite=Strict" +
                                    (secure ? "; Secure" : "");
        var boot = { cookies: cookieSuffix, ssr: ssr };
        if (sessions.byProxy) boot.login = "proxy";
        var entry = ssr && isNavigation(req, h) ? sessionFor(req, h) : null;
        function answer(r) {
            if (r) {
                boot.session = entry.id;
                if (typeof r.loc === "string") boot.loc = r.loc;
            }
            return { status: 200, type: "text/html; charset=utf-8", headers: headers,
                     body: shellPage(boot, r) };
        }
        if (!entry) return answer(null);
        var bp = parseInt(cookieOf(h, "wui_bp" + cookieSuffix), 10);
        // The hash the tab last had, for a Router: it is no part of a request.
        var loc = cookieOf(h, "wui_loc" + cookieSuffix) || "";
        try { loc = decodeURIComponent(loc); } catch (e) {}
        var where = [pathOf(req), isNaN(bp) ? -2 : bp, loc];
        var first = render(entry, where);
        if (!first) {
            log("◇ render failed:", entry.session.errorString);
            if (entry.session !== shared1 && !entry.ws) teardown(entry, "render failed");
            return answer(null);
        }
        if (!entry.statePeer) return answer(first);
        // Rendered before the wait, since that brings the document to its path, where a Route may ask
        // for something. Once more if anything came, but not brought there again: it may have moved
        // on by itself.
        return whenAnswered(entry.statePeer, ANSWER_LIMIT).then(function (asked) {
            var gone = entry.session !== shared1 && live.indexOf(entry) < 0;
            return answer(!gone && asked && render(entry, broadcast ? where : ["", -2, ""]) || first);
        });
    }

    // No `<` may be left: a "</script>" in a string would end the element.
    function inlineJson(v) { return JSON.stringify(v).replace(/</g, "\\u003c"); }

    function shellPage(boot, r) {
        var p = shellParts;
        var json = inlineJson(boot);
        if (r) json = json.slice(0, -1) + ',"state":' + r.state + "}";
        var head = "", body = "";
        if (r) {
            head = "<title>" + escapeHtml(r.title || "") + "</title>";
            (r.stylesheets || []).forEach(function (href) {
                head += '\n<link rel="stylesheet" data-wui-sheet href="' + escapeHtml(href) + '">';
            });
            body = r.html;
        }
        return p.beforeTitle + (r ? head : p.title) + p.beforeRoot +
               '<div id="wui"' + (r ? r.rootAttrs : "") + ">" + body + "</div>" +
               (r ? p.veilOff : p.veil) + p.beforeScript +
               '<script type="application/json" id="wui-boot">' + json + "</script>\n" + p.rest;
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
    // The shell in pieces, between which a page puts the rendered document.
    shellParts = (function (t) {
        var marks = ["<title>…</title>", '<div id="wui"></div>', '<div id="wui-veil" class="on"',
                     '<script src="/_qore/wui.js"></script>'];
        var at = marks.map(function (m) { return t.indexOf(m); });
        for (var i = 0; i < at.length; i++) if (at[i] < 0 || (i && at[i] < at[i - 1])) return null;
        return {
            beforeTitle: t.slice(0, at[0]), title: marks[0],
            beforeRoot: t.slice(at[0] + marks[0].length, at[1]),
            veil: t.slice(at[1] + marks[1].length, at[2] + marks[2].length),
            veilOff: t.slice(at[1] + marks[1].length, at[2]) + '<div id="wui-veil"',
            beforeScript: t.slice(at[2] + marks[2].length, at[3]),
            rest: t.slice(at[3])
        };
    })(shell);
    if (!shellParts) return fail("the embedded Wui shell is missing its splice points");
    // The newest mount is looked at first: /_qore/ wins over a folder of that name in the web root.
    if (webRoot) server.serveStatic(webRoot, "/");
    // Every other path gets the page: it may be a deep link of a Router.
    server.serveStatic(WEB_ASSETS + "/wui", "/", page);
    server.serveStatic(WEB_ASSETS, "/_qore/");
    // The web/ folder of a QML module, and nothing else of it, at /_qore/mod/<URI as a path>/
    // (plans/020-wui.md §9.14). It is in the module's resources, there since the document was
    // compiled above, or on the import path. The resources win.
    mods = moduleWebDirs(":/qt/qml");
    importPaths().forEach(function (p) {
        if (p.indexOf(":") === 1 || !new QFileInfo(p).isDir()) return;   // qrc:/…, exe-relative
        moduleWebDirs(p).forEach(function (m) {
            if (!mods.some(function (seen) { return seen.uri === m.uri; })) mods.push(m);
        });
    });
    mods.forEach(function (m) { server.serveStatic(m.dir, "/_qore/mod/" + m.uri + "/"); });
    if (mods.length) log("module assets:", mods.map(function (m) { return m.uri; }).join(", "));
    server.get("/", page);

    var listener = shared.listenOn(server, host, port);
    if (!listener.port || listener.port < 0)
        return fail(listener.error || "listen failed on " + shared.urlHost(host) + ":" + port +
                    " (address unavailable, port in use, or bad cert/key)");
    secure = shared.servedSecurely(listener);
    sessions.setListener(listener.port, secure);
    cookieSuffix = "_" + listener.port;
    print("serving " + qmlName + " on " + shared.urlHost(host) + ":" + listener.port +
          " (" + listener.scheme + ")" + (broadcast ? ", broadcast" : "") + " — waiting for browsers");
    print("web: " + shared.pageUrl(host, listener) +
          (sessions.byProxy ? " (login by the web server: " + sessions.header + ")"
           : sessions.enabled ? " (login required)" : "") +
          (webRoot ? " — assets from " + webRoot : "") + (ssr ? "" : " — no server render"));
    shared.warnAboutProxy(host, log);
    if (sessions.enabled && !sessions.byProxy && !secure)
        log("⚠ browser login over plain http — the token and the session cookie cross",
            "the network in the clear (set QOREJS_TLS_CERT/_KEY for https)");
    shared.announceMdns("web", host, listener.port, listener.scheme, log);
    shared.printPageQr(host, listener.port, listener.scheme, log);
}

function escapeHtml(t) {
    return String(t).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
                    .replace(/"/g, "&quot;");
}

// The module for --device: the proxies of the state seam, over a relay in the same engine. Returns
// { root }, for the import path, or { error }. The document is created here only for its interface;
// the instances that are used live in the sessions.
function makeDeviceModule(deviceName) {
    var abs = (deviceName.charAt(0) === "/") ? deviceName : new QDir(deviceName).absolutePath();
    var comp = Qt.createComponent(shared.docUrl(deviceName));
    if (comp.status === 3 /* Error */)
        return { error: "could not load " + deviceName + ": " + comp.errorString() };
    var dev = comp.createObject(null);
    if (!dev) return { error: "cannot instantiate " + deviceName + ": " + comp.errorString() };
    var name = publisher.typeName(dev, abs);     // before the probe is destroyed
    var iface;
    try {
        iface = proxy.localInterface(repl.interfaceOf(dev), dev);
    } finally {
        dev.destroy();
    }
    try {
        var source = proxy.generateType(name, iface, 0);
        return { root: __qoreMountFiles(
            proxy.localModuleFiles([{ name: name, source: source }], abs, iface)) };
    } catch (e) {
        return { error: "cannot generate the State module: " + e.message };
    }
}

// Every module below `root` (it has a qmldir) with a web/ folder
// -> { uri: "Qore/Network", dir: ":/qt/qml/Qore/Network/web" }.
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
