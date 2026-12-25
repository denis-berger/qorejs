// qorejs `--serve-state` host — embedded (qrc:/qorejs/serve-state-host.js),
// driven by runServeState() in remote-mode.cpp. The rung-5 device-state seam,
// SERVER half (plans/009-tui-remote.md §6.1).
//
// Loads a real device .qml headless, exposes its QMetaObject state over one
// Qore.HttpServer WebSocket. Streams property changes, relays a signal, answers
// method calls, and accepts property writes. No UI here — the client renders.
//
// argv (set by runServeState): <device.qml> [host:port] [--web-root <dir>]
// [--ble[=hciN]] [--ble-phy=<phy>] (host:port defaults to 0.0.0.0:4242). --ble also serves the
// seam over a BLE GATT link (ble-seam.js, plans/027-wui-local-home.md §8.3): a BLE
// central is one more peer, same frames, same authz. Needs the OPTIONAL Qore.HttpServer
// plugin — a build without QOREJS_BUILD_HTTPSERVER throws at the require below.
//
// The same server also answers plain HTTP for a BROWSER client (plans/020-wui.md
// §11.1, "rung 0"): `/` is the device's web UI, `/_auto/` the page generated
// from the interface, `/_qore/device-client.js` the client library both use.
// See resolveWebRoot below for where `/` comes from. On a host with any
// credential configured, a browser logs in at /_qore/login and authenticates
// the WebSocket with the session cookie that returns (see "browser login").
//
// Wire (JSON text frames, one message = one frame):
//   down: {t:"iface",id,name,hash,iface}  {t:"dump",id,props}
//         {t:"prop",id,name,value}  {t:"sig",id,name,args}
//         {t:"ret",rid,value,error}  {t:"error",msg}
//         {t:"log",rec:{level,category,file,line,time,msg}}
//   up:   {t:"call",rid,id,method,args}  {t:"set",id,name,value}
//         {t:"logfilter",default,filters}
//
// `iface` is repl.interfaceOf's InterfaceDesc (tui-remote §7) filtered down to
// what this server actually exposes — the client generates its proxy from it
// (lib/device-proxy.js) and cannot reproduce the filter itself (the streamable
// test needs live values). `name` is the proxy TYPE name; `hash` is the §10.14
// version guard.
//
// No async/await (V4, quirk #2) — plain callbacks.
var { HttpServer } = require('qore:httpserver');
// TLS binding, the upgrade auth gate, and the per-peer log-channel wiring are
// identical on both seams — they live in one qrc-embedded module.
var shared = require(':/qorejs/remote-shared.js');

// exit() is DEFERRED (quirk #7): it schedules the loop's exit and returns, so
// the statement after it still runs. Every failure path therefore has to unwind
// itself — hence one `return fail(msg)` idiom and a main() to return out of.
// Without it a rejected host:port would go on to load the device, attempt the
// bind, and print the "serving …" readiness line a harness greps for.
function fail(msg) { print(msg); exit(1); }

// The category the dispatch plane files a print() from THIS file under —
// discovered (log one record, read the ring's tail) instead of hardcoded, since
// it derives from the file's name by inference (quirk #35) and a rename would
// silently break a hardcoded stem. Probed ONCE at startup: the ring is
// process-global and the message handler runs on the EMITTING thread, so a
// Worker logging inside this window would both take the tail and lose its
// stderr line to muteChain. One narrow window at startup, before any client or
// worker exists, is the containment.

// Mute this host's own narration on `backend`. Applied at startup, again after
// every client-supplied `logfilter` (an exact key beats a mute, so a hostile
// peer could otherwise re-enable the ▶/◀ frame echoes and read back the method
// names, args and paths they carry), and again when a client goes away.
var muteOwn = shared.muteOwn;                          // see remote-shared.js

// --- source serving (§10.3) --------------------------------------------------
// A client with no local app.qml asks `{t:"srcget"}` and the device answers with
// the documents themselves. It rides the STATE socket rather than a serveStatic
// route on the same server, because this socket is already open, already
// authenticated (the upgrade gate) and already encrypted — an HTTP route would
// need its own copy of both.
//
// QOREJS_SERVE_SOURCE  = a .qml file, or a directory of them (opt-in: unset
//                        refuses, so a device never ships what it wasn't told to)
// QOREJS_SERVE_SOURCE_ENTRY = entry document when the source is a directory
//                        (default app.qml)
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
// Where `/` comes from — first present wins:
//   1. --web-root <dir>    deployment overrides the document (relative to CWD)
//   2. `_webRoot` property the document's own default UI (relative to the
//                          document's directory). The `_` keeps it off the wire —
//                          a plain `webRoot` would stream to every peer.
//   3. the auto page       generated client-side from the `iface` frame
// A NAMED root is authoritative: missing, or no index.html, fails startup
// rather than falling through to the auto page — a typo must not hide behind a
// working-but-wrong UI (the same rule as the JLink plugin's named library path).
//
// Everything served here is public by design: the pages and the client library
// carry no device data — that only flows over the WebSocket, behind the upgrade
// gate. The built-in assets are qrc-embedded, so an installed qorejs serves them
// with nothing on disk; a custom root is served from disk.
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
    // --- args ---
    // Positional <device.qml> [host:port], plus --web-root <dir> and
    // --ble[=hciN] / --ble-phy=<phy> / --ble-phy-allow=<set> (or QOREJS_BLE_PHY[_ALLOW];
    // ble-seam.js) anywhere after.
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

    // The device this POC exposes uses a fixed object id 0 (single instance).
    var OBJECT_ID = 0;

    // --- load the real device ---
    var comp = Qt.createComponent(shared.docUrl(qmlName));
    if (comp.status === 3 /* Error */)
        return fail("cannot load " + qmlName + ": " + comp.errorString());
    var device = comp.createObject(null);
    if (!device) return fail("createObject failed: " + comp.errorString());

    // Resolved now (it may read the document's `_webRoot`) and validated before
    // the bind, so a bad root never prints the "serving …" readiness line.
    var web = resolveWebRoot(webRootFlag, device, qmlName);
    if (web.error) return fail(web.error);

    // --- introspect: the QMetaObject IS the interface AND the ACL (§10.7) ---
    // repl.interfaceOf gives the full InterfaceDesc — properties WITH their real
    // metaobject types, plus signals, methods and enums. Declared-only by default,
    // so QObject noise (objectName/deleteLater/destroyed) never reaches the wire.
    var iface = repl.interfaceOf(device);

    // Stream only wire-serializable scalar state. Decide by the DECLARED type: an
    // object-valued property (the device's `property var _tick: Timer {}`) would
    // blow up JSON.stringify (quirk #26, circular). `var` properties come through as
    // QVariant, whose declared type says nothing — those alone fall back to a live
    // value check. Leading `_` stays the document-internal convention.
    var WIRE_TYPES = {
        bool: 1, int: 1, uint: 1, short: 1, ushort: 1, char: 1, uchar: 1,
        long: 1, ulong: 1, qlonglong: 1, qulonglong: 1, double: 1, float: 1,
        QString: 1
    };
    function isScalar(v) { var t = typeof v; return t === "string" || t === "number" || t === "boolean"; }
    // The leading `_` is the document-internal convention, and it has to hold
    // for METHODS as much as for properties: the method list is an ACL, so an
    // unfiltered `_readFile(path)` helper would be callable by any client (the
    // client codegen drops `_` names, so such a call can only ever come from a
    // hostile peer). Signals go the same way for consistency — an internal
    // signal is not part of the published interface.
    function internal(m) { return m.name.charAt(0) === "_"; }
    function streamable(p) {
        if (internal(p)) return false;
        if (WIRE_TYPES[p.type] || p.enumType) return true;
        return p.type === "QVariant" && isScalar(device[p.name]);
    }
    var props = iface.properties.filter(streamable);
    var propNames = props.map(function (p) { return p.name; });
    // Null prototypes: these are asked for names a peer sent, and "toString" is
    // a member of every plain object.
    var writable = Object.create(null);     // name -> true for a remotely settable prop
    props.forEach(function (p) { if (p.writable) writable[p.name] = true; });
    var notifyOf = Object.create(null);     // name -> NOTIFY signal name
    props.forEach(function (p) { if (p.notify) notifyOf[p.name] = p.notify; });
    // A method allow-list, so an inbound `call` can't reach an arbitrary callable
    // property on the device object — the metaobject bounds methods as well as
    // properties.
    var wireMethods = iface.methods.filter(function (m) { return !internal(m); });
    var methods = Object.create(null);
    wireMethods.forEach(function (m) { methods[m.name] = true; });
    var wireSignals = iface.signals.filter(function (s) { return !internal(s); });
    var signals = wireSignals.map(function (s) { return s.name; });

    // What actually goes on the wire: the exposed projection, not the raw walk. The
    // client generates its proxy from exactly this, so it declares exactly the
    // members the server will stream, call and accept.
    var wireIface = {
        typeName: iface.typeName,
        properties: props,
        signals: wireSignals,
        methods: wireMethods,
        enums: iface.enums
    };

    // The proxy TYPE name. interfaceOf reports the runtime metaobject name of a QML
    // document ("QObject_QML_4") — generated and meaningless to a client — so the
    // device names itself via objectName, falling back to the file stem.
    function typeNameFor() {
        if (device.objectName) return device.objectName;
        var stem = new QFileInfo(qmlName).baseName();
        return stem.charAt(0).toUpperCase() + stem.slice(1);
    }
    var exportName = typeNameFor();

    // §10.14 version guard: the client remembers this hash and refuses to keep
    // running against a device whose interface changed under it. Deterministic —
    // interfaceOf emits declaration order, so JSON.stringify is stable.
    var ifaceHash = QCryptographicHash.hashHex(JSON.stringify(wireIface),
                                               QCryptographicHash.Sha256);

    // §7: a non-CONSTANT property with no NOTIFY cannot stream — the client would
    // hold the connect-time value forever. Warn so the device author knows.
    var stale = props.filter(function (p) { return !p.notify && !p.constant; })
                     .map(function (p) { return p.name; });

    // --- console logging ---
    // print() -> stdout via Qt's message handler (quirk #8). QOREJS_SERVE_QUIET=1
    // silences the per-tick property stream (keeps connect/call/set/signal lines).
    var QUIET = Sys.getenv("QOREJS_SERVE_QUIET") === "1";
    function stamp() { return new Date().toISOString().slice(11, 23); }
    function log() { print(stamp(), Array.prototype.join.call(arguments, " ")); }
    log("interface:", exportName, "(" + iface.typeName + ")", "hash:", ifaceHash.slice(0, 12),
        "props:", JSON.stringify(propNames),
        "signals:", JSON.stringify(signals),
        "methods:", JSON.stringify(Object.keys(methods)));
    if (stale.length)
        log("WARN: no NOTIFY and not CONSTANT — the client will see a stale value:",
            stale.join(", "));

    // --- per-peer authorization (plans/021-remote-authz.md) ---------------------
    // Layered on the upgrade gate (installAuth): admission answers "may this peer
    // open a socket"; identity answers "who is it, and what may it touch". Active
    // only when the deployment supplied multi-principal config
    // (QOREJS_REMOTE_TOKENS/ACL); the legacy single token and the no-auth path
    // keep today's full surface, so the existing rung5 tests are unchanged.
    var principalSet = shared.loadPrincipals(function (why) { log("⚠", why); });
    if (principalSet.error) return fail(principalSet.error);
    var authzConfigured = principalSet.configured;
    var principals = principalSet.byToken;
    // Browser sessions (plans/020-wui.md §9.9a): the same credentials, traded once
    // for an HttpOnly cookie, because a browser can neither send an
    // Authorization header on a WebSocket handshake nor keep a token anywhere
    // page script cannot read it. Enabled iff any credential is configured.
    var sessions = shared.webSessions(principalSet);
    // Most peers that may connect but have not yet said `hello` (see the ws
    // handler).
    var MAX_PENDING = shared.maxPending();
    // The interface half of the policy lives IN the document, beside the members
    // it names — a `_acl` property (already `_`-prefixed ⇒ off the wire) and an
    // optional `_authorize` escape hatch. Inert unless authz is configured: no
    // principals ⇒ no roles ⇒ nothing to check (zero-config ⇒ today).
    var acl = (typeof device._acl !== "undefined" && device._acl) ? device._acl : null;
    var hasAuthorize = (typeof device._authorize === "function");
    // A BLE peer has no upgrade gate in front of it (no handshake headers, no
    // Origin): the in-band hello is its only admission, so --ble needs the
    // identity layer on (the legacy QOREJS_REMOTE_TOKEN alone leaves it off).
    if (bleAdapter && !authzConfigured)
        return fail("--ble needs per-peer credentials (QOREJS_REMOTE_TOKENS or QOREJS_REMOTE_ACL):" +
                    " a BLE peer has no upgrade gate, only its hello");

    // verb → object-form key; the verbs a member KIND implies under a bare rule.
    // An enum type is a read-only member for this purpose: it is part of the
    // published descriptor, so a role that may not read it must not receive it.
    var VERB_KEY = { r: "read", w: "write", x: "call", s: "signal" };
    var KIND_VERBS = { property: ["r", "w"], method: ["x"], signal: ["s"], enum: ["r"] };
    function roleIn(role, spec) {
        return (Array.isArray(spec) ? spec : [spec]).indexOf(role) >= 0;
    }
    // The core predicate. role null ⇒ non-authz full surface; undefined ⇒ authz
    // but not yet authenticated (deny); "@" ⇒ the legacy QOREJS_REMOTE_TOKEN
    // holder, admitted by loadPrincipals as a full-surface principal so that a
    // deployment can keep the upgrade gate AND add roles behind it. The
    // `_`/type floor is applied BEFORE this (props/wireMethods/wireSignals are
    // already filtered), so `_acl` only narrows further — it can never re-open a
    // `_` member.
    var authorizeThrew = false;          // reported once: it runs per member and peer
    // A member needs BOTH halves of the document's policy: the declarative rule,
    // and `_authorize`, which is asked about every member the rule lets through —
    // also one no rule names, so a document may do without `_acl` altogether.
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
        // Own-property lookups only: `name` reaches here from the wire, and an
        // inherited Object.prototype member ("constructor", "toString") must not
        // be mistaken for a rule.
        var has = function (k) { return Object.prototype.hasOwnProperty.call(acl, k); };
        var rule = has(name) ? acl[name] : (has("*") ? acl["*"] : null);
        if (rule === null || rule === undefined) return true;   // unnamed, no default
        // bare role(s): the kind's implied verbs, iff the peer's role matches.
        if (typeof rule === "string" || Array.isArray(rule))
            return roleIn(role, rule) && KIND_VERBS[kind].indexOf(verb) >= 0;
        // object form {read,write,signal,call}: per-verb role match.
        var spec = typeof rule === "object" ? rule[VERB_KEY[verb]] : null;
        return spec ? roleIn(role, spec) : false;
    }

    // A projected interface for a role: the floor (already in props/wireMethods/
    // wireSignals) narrowed by `allowed`, with write-denied readable properties
    // marked non-writable so codegen emits no setter. The hash is the §10.14
    // version guard computed over the PROJECTED descriptor (so a role change ⇒ a
    // different hash ⇒ interfaceChanged on the client).
    //
    // Cached per role, but ONLY when the document has no `_authorize`: a
    // declarative `_acl` is a process-lifetime constant, while `_authorize` is
    // arbitrary code that may answer differently over time. Caching its verdict
    // would freeze enforcement point 1 (the projection the client's proxy is
    // built from) at the first connect while points 2–4 stayed live — a peer's
    // proxy would keep members `_authorize` has since withdrawn. Recomputing per
    // connect is cheap; connects are rare.
    var projCache = Object.create(null);
    function buildProjection(role) {
        var key = String(role);
        if (!hasAuthorize && projCache[key]) return projCache[key];
        var p = props.filter(function (x) { return allowed(role, "r", x.name, "property"); })
                     .map(function (x) {
                         if (allowed(role, "w", x.name, "property")) return x;
                         var c = {}; for (var k in x) c[k] = x[k];
                         c.writable = false; return c;        // copy — do not mutate the floor
                     });
        var pNames = p.map(function (x) { return x.name; });
        var ms = wireMethods.filter(function (x) { return allowed(role, "x", x.name, "method"); });
        var ss = wireSignals.filter(function (x) { return allowed(role, "s", x.name, "signal"); });
        // Enums are part of the descriptor too — an `_acl` that names one (or a
        // "*" default that excludes this role) must keep it off this peer's wire.
        var es = iface.enums.filter(function (x) { return allowed(role, "r", x.name, "enum"); });
        var wire = { typeName: iface.typeName, properties: p,
                     signals: ss, methods: ms, enums: es };
        var hash = QCryptographicHash.hashHex(JSON.stringify(wire), QCryptographicHash.Sha256);
        var proj = { iface: wire, hash: hash, propNames: pNames };
        projCache[key] = proj;
        return proj;
    }

    // Send the peer its (projected) interface and dump. On a non-authz host
    // peer.role is null ⇒ the projection is the full surface (= today's wireIface
    // and ifaceHash, byte-for-byte).
    function sendIfaceAndDump(peer) {
        var proj = buildProjection(peer.role);
        var ifaceFrame = { t: "iface", id: OBJECT_ID, name: exportName,
                           hash: proj.hash, iface: proj.iface };
        if (!QUIET) log("▶", JSON.stringify(ifaceFrame));
        sendTo(peer, ifaceFrame);
        var dump = {};
        proj.propNames.forEach(function (n) {
            // One value without a JSON form must not cost the peer all the others.
            if (encode(device[n]) !== null) dump[n] = device[n];
            else log("⚠ property", n, "left out of the dump: its value has no JSON form");
        });
        if (!QUIET) log("▶", "dump ->", peer.id);
        sendTo(peer, { t: "dump", id: OBJECT_ID, props: dump });
    }

    // A peer has proven an identity — by `hello` (a qorejs client) or by its
    // upgrade's session cookie (a browser). From here both are the same peer.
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

    function denyLog(peer, verb, name) {
        log("✋ deny", peer.principal || "(unauth)", verb, name);
    }

    // --- serve ---
    var server = new HttpServer();
    shared.limitServer(server);
    // The server must outlive main(): a JS-constructed binding is
    // JavaScriptOwnership, and while GcPin now keeps a LISTENING server alive
    // regardless (lib/qore-core/gc-pin.h), keeping the handle reachable makes
    // that independent of the binding's internals.
    var globals = (function () { return this; })();     // quirk #32: no globalThis
    globals.__deviceServer = server;

    var peers = [];      // live clients (§10.5: multi-client)
    var nextPeerId = 1;

    // This server's OWN print() narration — the ▶/◀ frame echoes above all —
    // is not device state and must never go on the wire (shipping a frame echo
    // makes every frame log a frame; the echoes also carry method names, args
    // and paths a peer has no business reading). Its category is discovered
    // rather than hardcoded — see discoverOwnCategory.
    // The probe closure lives HERE on purpose: the category is inferred from
    // the emitting frame's file (quirk #35), so it must be this file.
    var ownCat = shared.discoverOwnCategory(function () { print(""); });

    // --- peer fan-out -------------------------------------------------------
    // Two rules, both learned the hard way (plans/009-tui-remote.md §10.5a): a send
    // to a dead peer must never throw into a device NOTIFY handler (an escaping
    // throw wedges V4 signal→JS dispatch for the whole process), and a peer must
    // have exactly ONE exit path, taken at most once — a wrapper can die without
    // ever emitting `closed`, so `closed` alone is not enough to retire one.
    // A third: a value the device document hands over may have no JSON form (a
    // QObject, a circular `var`). That is the value's problem, not the peer's:
    // the frame is left out, and a caller waiting for it gets an error.
    function encode(v) {
        try { return JSON.stringify(v); } catch (e) { return null; }
    }
    function sendTo(peer, frame) {
        var text = encode(frame);
        if (text === null && frame.t === "ret")
            text = encode({ t: "ret", rid: frame.rid, value: null,
                            error: "the return value has no JSON form" });
        if (text === null) return notSent(frame);
        sendText(peer, text);
    }
    function notSent(frame) {
        log("⚠ not sent:", frame.t, frame.name || "", "— its value has no JSON form");
    }
    function sendText(peer, text) {
        if (peer.closed) return;
        try {
            peer.ws.send(text);
        } catch (e) {
            // Socket wrapper gone (possibly without a `closed` signal). Retire
            // the peer here — the sender is the only place that finds out. Close
            // too: a peer still on the line must not go on believing it is served.
            dropPeer(peer, "send failed: " + String(e && e.message || e));
            try { peer.ws.close(1011, "send failed"); } catch (x) {}
        }
    }

    // Fan a frame out to every peer except `except` (the peer that wrote this very
    // property, suppressed by provenance — wui §9.1a mech 1), and skipping any peer
    // whose role may not receive it (§4.2 per-peer filter over the fan-out).
    // Logged ONCE, not per peer.
    function broadcast(frame, except, verb, kind) {
        var text = encode(frame);
        if (text === null) return notSent(frame);
        if (frame.t !== "prop" || !QUIET) log("▶", text);
        // Copy: dropPeer mutates `peers` from inside the loop on a failed send.
        peers.slice().forEach(function (p) {
            if (p === except) return;
            if (verb && !allowed(p.role, verb, frame.name, kind)) return;
            sendText(p, text);
        });
    }

    // The end of a `set`. A client shows its own write at once and gets no echo
    // of it, so it has to be told when the device holds something else: a value
    // that was clamped, rounded to the property's type, or refused.
    function settleWrite(peer, f) {
        var now = device[f.name], same = now === f.value;
        try { same = same || JSON.stringify(now) === JSON.stringify(f.value); } catch (e) {}
        if (!same) sendTo(peer, { t: "prop", id: OBJECT_ID, name: f.name, value: now });
    }

    // The single idempotent exit. Reached from `closed`, from a failed send, and
    // from the ws handler's own error path.
    function dropPeer(peer, why) {
        if (peer.closed) return;
        peer.closed = true;
        if (peer.helloTimer) { clearTimeout(peer.helloTimer); peer.helloTimer = null; }
        var i = peers.indexOf(peer);
        if (i >= 0) peers.splice(i, 1);
        // The log subscription belonged to THAT client. addBackend took
        // ownership, so removeBackend is the only way to give it back —
        // otherwise a server accumulates one dead sink per client ever seen.
        if (peer.logBackend) {
            Log.removeBackend(peer.logBackend);
            peer.logBackend = null;
        }
        log("▼ peer", peer.id, "gone (" + why + ") —", peers.length, "left");
    }

    // --- log channel (§6.4) ---
    // The device's log records ride the SAME WebSocket as its state, as a
    // distinct frame type — no second socket, no second port to open on an
    // embedded target. A CallbackBackend is the whole device side: LogCore fans
    // records to it on the main thread (deferred), we frame and send.
    //
    // One backend PER PEER, because the subscription is per-peer: a client
    // narrows what it receives with `logfilter`, and that filter lives in the
    // backend. `peer.sendingLog` (set by shared.attachLogBackend) closes the one
    // loop this creates: a failing ws.send warns, that warning is a record,
    // which would be sent, which would warn… (CallbackBackend has the same guard
    // one level down; both are cheap).
    function attachLogBackend(peer) {
        peer.logBackend = shared.attachLogBackend(
            peer, function (text) { peer.ws.send(text); }, ownCat, peer.logGrant);
    }

    // --- device -> peers (connected ONCE, for process lifetime) -------------
    // Hoisted out of the connect handler: with N peers, connecting per peer
    // would fire the same NOTIFY N times and leave one connection per client
    // ever seen. The device is a single shared object — one connection, one
    // fan-out.
    var writing = null;  // {peer, name} of the inbound `set` being applied

    propNames.forEach(function (n) {
        var sig = notifyOf[n];
        if (!sig || !device[sig] || !device[sig].connect) return;
        device[sig].connect(function () {
            if (!peers.length) return;
            // Provenance suppression: the peer that wrote THIS property already
            // has the value — echoing it back would fight its own local state.
            // Every other peer needs the update, and so does the writer for any
            // other property its write changed (a binding, a handler).
            broadcast({ t: "prop", id: OBJECT_ID, name: n, value: device[n] },
                      writing && writing.name === n ? writing.peer : null, "r", "property");
        });
    });

    signals.forEach(function (s) {
        if (!device[s] || !device[s].connect) return;
        device[s].connect(function () {
            if (!peers.length) return;
            var args = Array.prototype.slice.call(arguments);
            broadcast({ t: "sig", id: OBJECT_ID, name: s, args: args },
                      null, "s", "signal");
        });
    });

    log("log channel: shipping device records (muting own category '" + ownCat + "')");

    // One peer per WebSocket — and per linked BLE central, whose duck-typed
    // socket (ble-seam.js) has the same send/close/message/closed shape.
    function acceptPeer(ws) {
        // `sendingLog` is the re-entry guard shared.attachLogBackend sets; it is
        // declared here so the peer's shape is readable in one place.
        // role null  ⇒ non-authz host, full surface (today).
        // role undef ⇒ authz host, awaiting hello (deny everything until then).
        var peer = { id: nextPeerId++, ws: ws, closed: false, sendingLog: false,
                     logBackend: null, principal: null,
                     role: authzConfigured ? undefined : null,
                     logGrant: null, srcCap: !authzConfigured, helloTimer: null };
        peers.push(peer);
        log("▲ peer", peer.id, "connected from", ws.peerAddress ? ws.peerAddress() : "?",
            "—", peers.length, "now");

        // A browser's identity is its session cookie, and the upgrade gate has
        // already checked it — but the gate and this handler share nothing but
        // the socket, so the cookie is read again off the socket's own upgrade
        // request (plans/020-wui.md §9.9a gap 2). browserOriginOk mirrors the gate:
        // a cookie counts only beside an acceptable Origin.
        var cookieEntry = null;
        if (authzConfigured && sessions.enabled && ws.requestHeaders) {
            var hdrs = shared.lowerHeaders(ws.requestHeaders());
            if (shared.browserOriginOk(hdrs)) cookieEntry = sessions.verify(hdrs["cookie"]);
        }

        if (cookieEntry) {
            authenticate(peer, cookieEntry, "session cookie");
        } else if (authzConfigured) {
            // Cap the peers that have connected but not yet identified. Each one
            // costs a socket and a 5 s timer, and with QOREJS_REMOTE_TOKENS as the
            // ONLY knob there is no upgrade gate in front of them — so anyone who
            // can reach the port could otherwise hold unbounded sockets open and
            // guess tokens through them. Bounding the pending set is not rate
            // limiting (plans/021-remote-authz.md §7, still deferred); it just keeps
            // the un-gated window finite.
            var pending = 0;
            peers.forEach(function (p) { if (p.role === undefined) pending++; });
            if (pending > MAX_PENDING) {
                log("✋ peer", peer.id, "refused —", MAX_PENDING, "unidentified peers already");
                // "busy", not "unauthorized": a capacity refusal says nothing
                // about the peer's token (the wasm page drops a stored token
                // on "unauthorized").
                sendTo(peer, { t: "error", code: "busy", msg: "too many pending peers" });
                try { ws.close(4001, "busy"); } catch (e) {}
                dropPeer(peer, "pending cap");
                return;
            }
            // Withhold everything until hello: an unauthenticated socket gets no
            // iface, no dump, and no log backend (so no device records). Drop it
            // if it does not identify itself within the window.
            peer.helloTimer = setTimeout(function () {
                log("✋ peer", peer.id, "dropped — no hello within 5s");
                try { ws.close(4001, "hello timeout"); } catch (e) {}
                dropPeer(peer, "hello timeout");
            }, 5000);
        } else {
            attachLogBackend(peer);
            sendIfaceAndDump(peer);          // today: iface + dump on connect
        }

        // Property streaming (2) and signal relay (3) are NOT per-peer: they are
        // connected once for process lifetime above and fanned out by broadcast().

        // 4) inbound frames
        ws.message.connect(function (text) {
            if (peer.closed) return;
            var f;
            try { f = JSON.parse(text); } catch (e) { return; }
            if (!f) return;

            // hello is the identity layer (§2). Redacted in the echo — it carries
            // the credential, and the ▶/◀ frame echoes already ship to log backends.
            if (f.t === "hello") {
                log("◀", peer.id, "{hello}");
                if (!authzConfigured) return;         // non-authz host: ignore, already served
                if (peer.role !== undefined) return;  // already authenticated; ignore re-hello
                // lookupPrincipal, never a bare `principals[f.token]`: the token
                // is peer-supplied and would otherwise resolve inherited
                // Object.prototype members (see loadPrincipals).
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

            // Anything past here needs an identity on an authz host.
            if (authzConfigured && peer.role === undefined) {
                sendTo(peer, { t: "error", code: "unauthorized", msg: "hello required" });
                return;
            }

            // The client's question whether anybody is still there: a device that
            // lost power closes nothing, and its sockets look open for minutes.
            if (f.t === "ping") { sendTo(peer, { t: "pong" }); return; }

            log("◀", peer.id, text);
            if (f.t === "call") {
                var res = { t: "ret", rid: f.rid, value: null, error: "" };
                try {
                    // The declared method set is the ACL floor (`_`/non-method);
                    // allowed() narrows it per role. A denied method is HIDDEN
                    // ("no method") — its existence is not disclosed to this peer.
                    if (typeof f.method !== "string" || !methods[f.method] || !allowed(peer.role, "x", f.method, "method"))
                        throw new Error("no method " + f.method);
                    var fn = device[f.method];
                    if (typeof fn !== "function") throw new Error("no method " + f.method);
                    res.value = fn.apply(device, f.args || []);
                } catch (e) { res.error = String(e && e.message || e); }
                sendTo(peer, res);                       // a return goes to its caller
            } else if (f.t === "set") {
                // Hidden if not streamed or read-denied ("no property"); read-only
                // if meta non-writable; FORBIDDEN if meta-writable but role-write-
                // denied (existence is already disclosed by the projection, §5).
                if (propNames.indexOf(f.name) < 0 || !allowed(peer.role, "r", f.name, "property")) {
                    sendTo(peer, { t: "error", msg: "no property " + f.name }); return;
                }
                if (!writable[f.name]) {
                    sendTo(peer, { t: "error", msg: f.name + " is read-only" }); return;
                }
                if (!allowed(peer.role, "w", f.name, "property")) {
                    denyLog(peer, "w", f.name);
                    sendTo(peer, { t: "error", code: "forbidden", name: f.name,
                                   msg: "forbidden: " + f.name });
                    settleWrite(peer, f); return;
                }
                // Provenance: name the writer for the duration of the assignment.
                // QML property NOTIFY emits synchronously inside it, so the
                // broadcast that skips this peer (and reaches every other) has
                // already happened by the time the assignment returns — clear
                // inline, not on a 0-timer (that left it set across a tick and
                // could wrongly suppress a device-originated change).
                writing = { peer: peer, name: f.name };
                try {
                    device[f.name] = f.value;
                    log("  set", f.name, "=", JSON.stringify(f.value));
                } catch (e) {                    // a value of the wrong type
                    log("  set", f.name, "refused:", String(e && e.message || e));
                    sendTo(peer, { t: "error", code: "invalid", name: f.name,
                                   msg: f.name + ": " + String(e && e.message || e) });
                } finally { writing = null; }
                settleWrite(peer, f);
            } else if (f.t === "logfilter") {
                // The client narrows its OWN log subscription (§6.4) — the filter
                // lives in that peer's backend, so one peer's choice cannot widen
                // or narrow another's. applyLogFilter re-asserts the mute LAST
                // (an exact key beats it) and then clamps to the principal's
                // category grant, so the subscription can only narrow what the
                // principal was already allowed (§4.4).
                shared.applyLogFilter(peer.logBackend, f, ownCat, peer.logGrant);
            } else if (f.t === "srcget") {
                // Source serving (§10.3): the client has no app.qml and asks the
                // device for one. Opt-in — an unset QOREJS_SERVE_SOURCE refuses.
                // Under authz, `src` is a capability granted per role (default
                // off for anything but the full-surface principal), so a peer
                // without it is refused even when the master switch is on —
                // and is refused first, so it does not learn how that is set.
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

    // Auth gate BEFORE the bind: an unauthenticated peer is refused at the
    // upgrade, so it never reaches the device's metaobject at all.
    var gated = shared.installAuth(server, function (why) { log("✋", why); }, sessions,
                                   true /* helloIdentifies: this protocol has hello */);
    // Two independent gates, so two independent warnings. `gated` is the UPGRADE
    // gate (QOREJS_REMOTE_TOKEN / QOREJS_ALLOW_ORIGIN); authz is the identity
    // layer behind it. Either one keeps an anonymous peer away from the source
    // bundle — under authz `src` is a per-role capability — so the old warning
    // must not fire on an authz host that has no legacy token.
    if (Sys.getenv("QOREJS_SERVE_SOURCE") && !gated && !authzConfigured)
        log("⚠ serving source with no QOREJS_REMOTE_TOKEN — anyone who can reach",
            "the port can read the app documents");
    if (authzConfigured && !gated)
        log("⚠ per-peer authorization with no upgrade gate — anyone who can reach",
            "the port may open a socket and attempt a hello (set QOREJS_REMOTE_TOKEN",
            "as well, or QOREJS_ALLOW_ORIGIN, to gate the upgrade itself)");

    // Static mounts are checked newest first, so the fixed paths go on AFTER
    // `/` and shadow a same-named directory in a custom root.
    server.serveStatic(web.dir, "/");
    server.serveStatic(WEB_ASSETS + "/auto", "/_auto/");
    server.serveStatic(WEB_ASSETS, "/_qore/");
    // The page's relative URLs need the slash; a bare /_auto would otherwise
    // fall through to the `/` mount and 404.
    server.get("/_auto", function () {
        return { status: 301, headers: { "Location": "/_auto/" }, body: "" };
    });

    // Browser login: POST /_qore/login, POST /_qore/logout, GET /_qore/session
    // (see remote-shared.js installWebLogin). Explicit routes beat the /_qore/
    // static mount.
    shared.installWebLogin(server, sessions, log);

    var listener = shared.listenOn(server, host, port);
    var bound = listener.port;
    if (!bound || bound < 0)
        return fail(listener.error || "listen failed on " + shared.urlHost(host) + ":" + port +
                    " (address unavailable, port in use, or bad cert/key)");
    sessions.setListener(bound, listener.scheme === "wss");
    // Line the client/test greps for the chosen port (mirrors serve-host.js).
    // Only ever printed on a live listener — see fail() above.
    print("serving " + qmlName + " on " + shared.urlHost(host) + ":" + bound +
          " (" + listener.scheme + ") — waiting for clients");
    print("web: " + (listener.scheme === "wss" ? "https" : "http") + "://" +
          (host === "0.0.0.0" || host === "::" ? "<this-host>" : shared.urlHost(host)) + ":" + bound + "/ (" +
          (web.source === "auto" ? "auto page" : web.source + " " + web.dir) +
          "; generated page at /_auto/" + (sessions.enabled ? "; browser login required" : "") + ")");
    if (sessions.enabled && listener.scheme !== "wss")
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
            // The session bus has no BlueZ to register with; the exported
            // tree stays, and the test drives it the way BlueZ would.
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
