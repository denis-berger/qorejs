// The `--serve-state` host: loads a device document headless and serves its properties,
// signals and methods over one WebSocket (state-publisher.js), with a web UI over plain HTTP
// on the same port, and with --ble the same frames over a GATT link (ble-seam.js).
// Started by runServeState() in remote-mode.cpp. The wire: docs/tui/15-device-state.md.
var { HttpServer } = require('qore:httpserver');
var shared = require(':/qorejs/remote-shared.js');
var publisher = require(':/qorejs/state-publisher.js');

// exit() is deferred (quirk #7): only `return fail(msg)` keeps a host with a bad argument from
// going on to bind and to print the "serving" line.
function fail(msg) { print(msg); exit(1); }

// --- source serving (§10.3) --------------------------------------------------
// The answer to {t:"srcget"}: QOREJS_SERVE_SOURCE, a .qml file or a directory of them. It goes
// over the state socket, which is authenticated and encrypted already.
var SRC_MAX_BYTES = 1024 * 1024;      // a UI bundle, not a file server
function readSourceBundle() {
    var src = Sys.getenv("QOREJS_SERVE_SOURCE");
    if (!src) return { error: "source serving not enabled on this device" };

    var info = new QFileInfo(src);
    if (!info.exists()) return { error: "source path does not exist" };

    var dir, names, entry;
    if (info.isDir()) {
        dir = info.absoluteFilePath();
        names = Fs.list(dir, ["*.qml", "*.js", "qmldir"]);
        entry = Sys.getenv("QOREJS_SERVE_SOURCE_ENTRY") || "app.qml";
    } else {
        dir = info.absolutePath();
        names = [info.fileName()];
        entry = info.fileName();
    }

    var files = {}, total = 0, found = false;
    for (var i = 0; i < names.length; i++) {
        var name = String(names[i]);
        var f = new QFile(dir + "/" + name);
        if (!f.open(QIODevice.ReadOnly)) continue;
        var text = String(f.readAll());
        f.close();
        total += text.length;
        if (total > SRC_MAX_BYTES)
            return { error: "source bundle exceeds " + SRC_MAX_BYTES + " bytes" };
        files[name] = text;
        if (name === entry) found = true;
    }
    if (!found) return { error: "entry document '" + entry + "' not found" };
    return { entry: entry, files: files };
}

// --- web UI (plans/020-wui.md §11.1) ----------------------------------------------
// Where `/` comes from: --web-root, else the document's `_webRoot` (relative to the document),
// else the generated page. A root that was named but cannot be used is an error, not a reason
// to show the generated page. Files from here are public: no login stands in front of them.
var WEB_ASSETS = ":/qorejs/web";
function resolveWebRoot(flagDir, device, qmlPath) {
    var dir = null, source = "auto";
    if (flagDir) {
        dir = new QFileInfo(flagDir).absoluteFilePath();
        source = "--web-root";
    } else if (typeof device._webRoot === "string" && device._webRoot) {
        var docDir = new QFileInfo(qmlPath).absolutePath();
        dir = new QFileInfo(device._webRoot.charAt(0) === "/" ? device._webRoot
                            : docDir + "/" + device._webRoot).absoluteFilePath();
        source = "_webRoot";
    }
    if (!dir) return { dir: WEB_ASSETS + "/auto", source: source };
    var info = new QFileInfo(dir);
    if (!info.isDir())
        return { error: "web root (" + source + ") is not a directory: " + dir };
    if (!new QFileInfo(dir + "/index.html").isFile())
        return { error: "web root (" + source + ") has no index.html: " + dir };
    return { dir: dir, source: source };
}

function main() {
    var pos = [], webRootFlag = "", bleAdapter = "", blePhy = Sys.getenv("QOREJS_BLE_PHY");
    var blePhyAllow = Sys.getenv("QOREJS_BLE_PHY_ALLOW") || null;   // null: ble-seam's default
    for (var ai = 1; ai < argv.length; ai++) {
        if (argv[ai].indexOf("--ble-phy=") === 0) {
            blePhy = argv[ai].slice(10);
        } else if (argv[ai].indexOf("--ble-phy-allow=") === 0) {
            blePhyAllow = argv[ai].slice(16);
        } else if (argv[ai] === "--ble" || argv[ai].indexOf("--ble=") === 0) {
            bleAdapter = argv[ai].slice(6) || "hci0";
        } else if (argv[ai] === "--web-root") {
            webRootFlag = argv[++ai] || "";
            if (!webRootFlag) return fail("--web-root requires a directory");
        } else {
            pos.push(argv[ai]);
        }
    }
    var qmlName = pos[0] || "";
    if (!qmlName) return fail("usage: qorejs --serve-state <device.qml> [host:port] [--web-root <dir>] [--ble[=hciN]] [--ble-phy=<phy>]");
    if (blePhy && !bleAdapter) return fail("--ble-phy needs --ble");
    var addr = shared.parseBind(pos[1] || "0.0.0.0:4242");
    if (!addr) return fail("invalid host:port '" + pos[1] + "'");
    var host = addr.host, port = addr.port;
    var badProxy = shared.proxyError();
    if (badProxy) return fail(badProxy);

    // --- load the real device ---
    var comp = Qt.createComponent(shared.docUrl(qmlName));
    if (comp.status === 3 /* Error */)
        return fail("cannot load " + qmlName + ": " + comp.errorString());
    var device = comp.createObject(null);
    if (!device) return fail("createObject failed: " + comp.errorString());

    // Before the bind: a bad root must not get as far as the "serving" line.
    var web = resolveWebRoot(webRootFlag, device, qmlName);
    if (web.error) return fail(web.error);

    // QOREJS_SERVE_QUIET=1 leaves out what changes all the time, not calls and connects.
    var QUIET = Sys.getenv("QOREJS_SERVE_QUIET") === "1";
    function stamp() { return new Date().toISOString().slice(11, 23); }
    function log() { print(stamp(), Array.prototype.join.call(arguments, " ")); }

    // --- per-peer authorization (plans/021-remote-authz.md) ---
    // installAuth decides who may open a socket, this who the peer is and what it may touch.
    // Only with QOREJS_REMOTE_TOKENS or _ACL; without them every peer gets everything.
    var principalSet = shared.loadPrincipals(function (why) { log("⚠", why); });
    if (principalSet.error) return fail(principalSet.error);
    var authzConfigured = principalSet.configured;
    var principals = principalSet.byToken;
    // For browsers, which cannot send an Authorization header with a WebSocket: the same
    // credentials, traded for an HttpOnly cookie (plans/020-wui.md §9.9a).
    var sessions = shared.webSessions(principalSet);
    var MAX_PENDING = shared.maxPending();
    // The document's own half of the policy. Without principals it has no effect.
    var acl = (typeof device._acl !== "undefined" && device._acl) ? device._acl : null;
    var hasAuthorize = (typeof device._authorize === "function");
    // A BLE peer passes no upgrade gate: its hello is the only admission.
    if (bleAdapter && !authzConfigured)
        return fail("--ble needs per-peer credentials (QOREJS_REMOTE_TOKENS or QOREJS_REMOTE_ACL):" +
                    " a BLE peer has no upgrade gate, only its hello");

    // The verbs a bare rule implies. Enums are part of the interface a peer is sent, so they
    // can be denied like a property.
    var VERB_KEY = { r: "read", w: "write", x: "call", s: "signal" };
    var KIND_VERBS = { property: ["r", "w"], method: ["x"], signal: ["s"], enum: ["r"] };
    function roleIn(role, spec) {
        return (Array.isArray(spec) ? spec : [spec]).indexOf(role) >= 0;
    }
    var authorizeThrew = false;          // reported once: it runs per member and peer
    // role: null = no authorization configured, everything allowed; undefined = no hello yet,
    // nothing allowed; "@" = the holder of QOREJS_REMOTE_TOKEN, everything allowed.
    // `_` members never get here (state-publisher.js), so no rule can open one. _authorize is
    // asked about every member the rules let through, also one they do not name.
    function allowed(role, verb, name, kind) {
        if (role === null || role === "@") return true;
        if (role === undefined) return false;
        if (!ruleAllows(role, verb, name, kind)) return false;
        if (!hasAuthorize) return true;
        try { return !!device._authorize(role, verb, name); }
        catch (e) {
            if (!authorizeThrew) log("⚠ _authorize threw — denied:", String(e && e.message || e));
            authorizeThrew = true;
            return false;
        }
    }
    function ruleAllows(role, verb, name, kind) {
        if (!acl) return true;                       // no _acl ⇒ no rule to meet
        // `name` comes from the wire: "constructor" must not find a member of Object.prototype.
        var has = function (k) { return Object.prototype.hasOwnProperty.call(acl, k); };
        var rule = has(name) ? acl[name] : (has("*") ? acl["*"] : null);
        if (rule === null || rule === undefined) return true;   // unnamed, no default
        // Bare role(s), else the object form {read, write, signal, call}.
        if (typeof rule === "string" || Array.isArray(rule))
            return roleIn(role, rule) && KIND_VERBS[kind].indexOf(verb) >= 0;
        var spec = typeof rule === "object" ? rule[VERB_KEY[verb]] : null;
        return spec ? roleIn(role, spec) : false;
    }

    // The interface as this role may see it, with a hash of its own (§10.14): another role is
    // another interface to the client. Not cached when there is an _authorize, whose answers
    // may change: the client's proxy would keep members that were withdrawn since.
    var projCache = Object.create(null);
    function buildProjection(role) {
        var key = String(role);
        if (!hasAuthorize && projCache[key]) return projCache[key];
        var p = iface.properties.filter(function (x) { return allowed(role, "r", x.name, "property"); })
                     .map(function (x) {
                         if (allowed(role, "w", x.name, "property")) return x;
                         var c = {}; for (var k in x) c[k] = x[k];
                         c.writable = false; return c;        // copy — do not mutate the floor
                     });
        var pNames = p.map(function (x) { return x.name; });
        var ms = iface.methods.filter(function (x) { return allowed(role, "x", x.name, "method"); });
        var ss = iface.signals.filter(function (x) { return allowed(role, "s", x.name, "signal"); });
        var es = iface.enums.filter(function (x) { return allowed(role, "r", x.name, "enum"); });
        var wire = { typeName: iface.typeName, properties: p,
                     signals: ss, methods: ms, enums: es };
        var hash = QCryptographicHash.hashHex(JSON.stringify(wire), QCryptographicHash.Sha256);
        var proj = { iface: wire, hash: hash, propNames: pNames };
        projCache[key] = proj;
        return proj;
    }

    function sendIfaceAndDump(peer) { pub.sendState(peer, buildProjection(peer.role)); }

    // By `hello`, or by the session cookie of a browser. From here both are the same peer.
    function authenticate(peer, entry, via) {
        if (peer.helloTimer) { clearTimeout(peer.helloTimer); peer.helloTimer = null; }
        peer.principal = entry.principal;
        peer.role = entry.role;
        peer.logGrant = entry.logGrant;       // [] ⇒ none; null would mean unrestricted
        peer.srcCap = !!entry.src;             // "@" carries src:true
        attachLogBackend(peer);               // now that the grant is known
        log("● peer", peer.id, "auth as", peer.principal, "(role " + peer.role + ") via", via,
            "caps:", JSON.stringify(peer.srcCap ? ["src"] : []));
        sendTo(peer, { t: "welcome", principal: peer.principal, role: peer.role,
                       caps: peer.srcCap ? ["src"] : [] });
        sendIfaceAndDump(peer);
    }

    // --- the document on the wire ---
    var pub = publisher.publish(device, qmlName, {
        log: log, echo: log, quiet: QUIET, allowed: allowed, denied: denyLog,
        onDrop: function (peer, why) {
            if (peer.helloTimer) { clearTimeout(peer.helloTimer); peer.helloTimer = null; }
            // addBackend() took ownership: nothing else ever frees it.
            if (peer.logBackend) {
                Log.removeBackend(peer.logBackend);
                peer.logBackend = null;
            }
            log("▼ peer", peer.id, "gone (" + why + ") —", peers.length, "left");
        }
    });
    var iface = pub.iface, peers = pub.peers;
    var sendTo = pub.sendTo, dropPeer = pub.dropPeer;
    function names(list) { return JSON.stringify(list.map(function (m) { return m.name; })); }
    log("interface:", pub.name, "(" + iface.typeName + ")", "hash:", pub.hash.slice(0, 12),
        "props:", names(iface.properties), "signals:", names(iface.signals),
        "methods:", names(iface.methods));
    if (pub.stale.length)
        log("WARN: no NOTIFY and not CONSTANT — the client will see a stale value:",
            pub.stale.join(", "));

    function denyLog(peer, verb, name) {
        log("✋ deny", peer.principal || "(unauth)", verb, name);
    }

    // --- serve ---
    var server = new HttpServer();
    shared.limitServer(server);
    // Keeps the server reachable for the garbage collector after main() has returned.
    var globals = (function () { return this; })();     // quirk #32: no globalThis
    globals.__deviceServer = server;

    var nextPeerId = 1;

    // What this host prints must not go out as a log record: each echo of a frame would make
    // another frame, and it names methods and arguments. The probe has to be in this file, the
    // category comes from the file that logs (quirk #35).
    var ownCat = shared.discoverOwnCategory(function () { print(""); });

    // --- log channel (§6.4) ---
    // One backend per peer: the filter a peer asks for lives in it.
    function attachLogBackend(peer) {
        peer.logBackend = shared.attachLogBackend(
            peer, function (text) { peer.ws.send(text); }, ownCat, peer.logGrant);
    }

    log("log channel: shipping device records (muting own category '" + ownCat + "')");

    // `ws`: a WebSocket, or a BLE central that looks like one (ble-seam.js).
    function acceptPeer(ws) {
        var peer = { id: nextPeerId++, ws: ws, closed: false, sendingLog: false,
                     logBackend: null, principal: null,
                     role: authzConfigured ? undefined : null,
                     logGrant: null, srcCap: !authzConfigured, helloTimer: null };
        peers.push(peer);
        log("▲ peer", peer.id, "connected from", shared.socketAddress(ws),
            "—", peers.length, "now");

        // The upgrade gate has checked the cookie already, but passes nothing on: read it again,
        // under the same condition, an acceptable Origin.
        var cookieEntry = null;
        if (authzConfigured && sessions.enabled && ws.requestHeaders) {
            var hdrs = shared.lowerHeaders(ws.requestHeaders());
            if (shared.browserOriginOk(hdrs)) cookieEntry = sessions.verify(hdrs["cookie"]);
        }

        if (cookieEntry) {
            authenticate(peer, cookieEntry, "session cookie");
        } else if (authzConfigured) {
            // With QOREJS_REMOTE_TOKENS alone there is no upgrade gate: without a cap, whoever
            // reaches the port could hold any number of sockets and try tokens on them.
            var pending = 0;
            peers.forEach(function (p) { if (p.role === undefined) pending++; });
            if (pending > MAX_PENDING) {
                log("✋ peer", peer.id, "refused —", MAX_PENDING, "unidentified peers already");
                // Not "unauthorized", on which the wasm page drops its stored token.
                sendTo(peer, { t: "error", code: "busy", msg: "too many pending peers" });
                try { ws.close(4001, "busy"); } catch (e) {}
                dropPeer(peer, "pending cap");
                return;
            }
            // Until its hello a peer gets nothing: no interface, no state, no log records.
            peer.helloTimer = setTimeout(function () {
                log("✋ peer", peer.id, "dropped — no hello within 5s");
                try { ws.close(4001, "hello timeout"); } catch (e) {}
                dropPeer(peer, "hello timeout");
            }, 5000);
        } else {
            attachLogBackend(peer);
            sendIfaceAndDump(peer);
        }

        ws.message.connect(function (text) {
            if (peer.closed) return;
            var f;
            try { f = JSON.parse(text); } catch (e) { return; }
            if (!f) return;

            // Echoed without its content, which is the credential.
            if (f.t === "hello") {
                log("◀", peer.id, "{hello}");
                if (!authzConfigured) return;         // non-authz host: ignore, already served
                if (peer.role !== undefined) return;  // already authenticated; ignore re-hello
                var entry = shared.lookupPrincipal(principals, f.token);
                if (!entry) {
                    denyLog(peer, "hello", f.token ? "(bad token)" : "(no token)");
                    sendTo(peer, { t: "error", code: "unauthorized", msg: "unauthorized" });
                    try { ws.close(4001, "unauthorized"); } catch (e) {}
                    dropPeer(peer, "unauthorized");
                    return;
                }
                authenticate(peer, entry, "hello");
                return;
            }

            if (authzConfigured && peer.role === undefined) {
                sendTo(peer, { t: "error", code: "unauthorized", msg: "hello required" });
                return;
            }

            // A device that lost power closes nothing, so clients ask.
            if (f.t === "ping") { sendTo(peer, { t: "pong" }); return; }

            log("◀", peer.id, text);
            if (pub.handle(peer, f)) return;            // a call or a write
            if (f.t === "logfilter") {
                shared.applyLogFilter(peer.logBackend, f, ownCat, peer.logGrant);
            } else if (f.t === "srcget") {
                // Refused before the bundle is read: a peer without the capability must not learn
                // whether source is served at all.
                if (!peer.srcCap) {
                    denyLog(peer, "src", "srcget");
                    sendTo(peer, { t: "error", code: "forbidden", name: "src",
                                   msg: "forbidden: source serving" });
                    return;
                }
                var bundle = readSourceBundle();
                sendTo(peer, bundle.error ? { t: "error", msg: bundle.error }
                                          : { t: "src", entry: bundle.entry, files: bundle.files });
            }
        });

        ws.closed.connect(function () { dropPeer(peer, "closed"); });
    }
    server.ws('/device', acceptPeer);

    // Installed before the bind, so that nobody gets in ahead of it.
    var gated = shared.installAuth(server, function (why) { log("✋", why); }, sessions,
                                   true /* helloIdentifies: this protocol has hello */);
    // Two gates, two warnings: either one keeps strangers away from the source.
    if (Sys.getenv("QOREJS_SERVE_SOURCE") && !gated && !authzConfigured)
        log("⚠ serving source with no QOREJS_REMOTE_TOKEN — anyone who can reach",
            "the port can read the app documents");
    if (authzConfigured && !gated)
        log("⚠ per-peer authorization with no upgrade gate — anyone who can reach",
            "the port may open a socket and attempt a hello (set QOREJS_REMOTE_TOKEN",
            "as well, or QOREJS_ALLOW_ORIGIN, to gate the upgrade itself)");

    // The newest mount is looked at first: these win over a directory of the same name in `/`.
    server.serveStatic(web.dir, "/");
    server.serveStatic(WEB_ASSETS + "/auto", "/_auto/");
    server.serveStatic(WEB_ASSETS, "/_qore/");
    // The relative URLs of the page need the slash.
    server.get("/_auto", function () {
        return { status: 301, headers: { "Location": "/_auto/" }, body: "" };
    });

    shared.installWebLogin(server, sessions, log);

    var listener = shared.listenOn(server, host, port);
    var bound = listener.port;
    if (!bound || bound < 0)
        return fail(listener.error || "listen failed on " + shared.urlHost(host) + ":" + port +
                    " (address unavailable, port in use, or bad cert/key)");
    var secure = shared.servedSecurely(listener);
    sessions.setListener(bound, secure);
    // Tests and scripts wait for this line and take the port from it.
    print("serving " + qmlName + " on " + shared.urlHost(host) + ":" + bound +
          " (" + listener.scheme + ") — waiting for clients");
    print("web: " + shared.pageUrl(host, listener) + " (" +
          (web.source === "auto" ? "auto page" : web.source + " " + web.dir) +
          "; generated page at /_auto/" + (sessions.enabled ? "; browser login required" : "") + ")");
    shared.warnAboutProxy(host, log);
    if (sessions.enabled && !secure)
        log("⚠ browser login over plain http — the token and the session cookie cross",
            "the network in the clear (set QOREJS_TLS_CERT/_KEY for https)");
    shared.announceMdns("state", host, bound, listener.scheme, log);
    shared.printPageQr(host, bound, listener.scheme, log);

    if (bleAdapter) {
        var bleName = Sys.getenv("QOREJS_BLE_NAME") || "qorejs";
        var ble = require(':/qorejs/ble-seam.js').serve({
            adapter: bleAdapter, name: bleName, bus: Sys.getenv("QOREJS_BLE_BUS") || "system",
            advertise: Sys.getenv("QOREJS_BLE_BUS") !== "session",   // tests: no BlueZ there
            phy: blePhy, phyAllow: blePhyAllow === null ? undefined : blePhyAllow,
            log: function (m) { log(m); }, onPeer: acceptPeer
        });
        bleLink = ble;                       // kept: the elements live as long as the host
        var testBus = Sys.getenv("QOREJS_BLE_BUS") === "session";
        ble.ready.then(function () {
            print("ble: serving the seam on " + bleAdapter + " as '" + bleName.slice(0, 8) + "'");
            log("⚠ BLE: an unbonded link carries the hello token in the clear");
        }).catch(function (e) {
            // No BlueZ on the session bus: there the test acts as BlueZ.
            if (testBus)
                return print("ble: test bus " +
                             new (require('qore:dbus').DBusConnection)("session").baseService() +
                             " tree " + ble.server.path + " (" + (e && e.message || e) + ")");
            fail("ble: " + (e && e.message || e));
        });
    }
}

var bleLink = null;

main();
