// Shared remote-seam host plumbing — embedded as qrc:/qorejs/remote-shared.js
// and `require(':/qorejs/remote-shared.js')`d by the four remote hosts
// (serve-host.js, serve-state-host.js, remote-state-host.js). It holds the parts
// that are IDENTICAL on both seams: TLS binding, the WebSocket auth gate, the
// client's handshake options, and the per-peer log-channel wiring.
//
// remote-client.qml cannot `require` (it is a QML document), so it reads the
// same env vars inline — the knobs, not the code, are the contract.
//
// No async/await (V4, quirk #2).

// ---------------------------------------------------------------- transport --

// Bind `server` (a Qore.HttpServer) with TLS when QOREJS_TLS_CERT + _KEY are
// set, plain otherwise. Returns {port, scheme}; port 0 means the bind failed.
function listenOn(server, host, port) {
    var certFile = Sys.getenv("QOREJS_TLS_CERT");
    var keyFile  = Sys.getenv("QOREJS_TLS_KEY");
    if (certFile && keyFile) {
        return { port: server.listenTls(certFile, keyFile, host, port,
                                        Sys.getenv("QOREJS_TLS_KEY_ALGO") || "rsa",
                                        Sys.getenv("QOREJS_TLS_PASS") || ""),
                 scheme: "wss" };
    }
    return { port: server.listen(host, port), scheme: "ws" };
}

// Options for a client's WebSocket.open(url, options) — credential + TLS trust.
function clientOptions() {
    var opts = {};
    var token = Sys.getenv("QOREJS_REMOTE_TOKEN");
    if (token) opts.headers = { "Authorization": "Bearer " + token };
    if (Sys.getenv("QOREJS_TLS_INSECURE") === "1") opts.insecure = true;
    var ca = Sys.getenv("QOREJS_TLS_CA");
    if (ca) opts.caFile = ca;
    return opts;
}

// ---------------------------------------------------------------------- auth --

// Install the upgrade gate on `server`, if any knob asks for one. Two rules:
//
//   QOREJS_REMOTE_TOKEN  — require `Authorization: Bearer <token>`. A qorejs
//                          peer sends it via clientOptions().
//   QOREJS_ALLOW_ORIGIN  — comma-separated allow-list for browser peers. When
//                          SET, an unlisted Origin is REFUSED (a browser can be
//                          made to send a cookie-bearing request by any page, so
//                          that is exactly the request we do not want to
//                          honour), and a MISSING Origin is refused too unless a
//                          token is also in force — otherwise the list is
//                          bypassed by simply not sending the header. A qorejs
//                          client sends no Origin, so pair the list with
//                          QOREJS_REMOTE_TOKEN when both peer kinds must get in.
//                          When UNSET the header is not consulted at all: a
//                          token-only host authorizes by token, and a browser
//                          cannot forge one (the WebSocket API cannot set an
//                          Authorization header, so no third-party page can
//                          supply it).
//
// With no knobs set, reachable on the port stays the only ADMISSION gate (the
// hosts warn about it where it matters) — only the foreign-origin refusal below
// applies.
// Compare two strings without leaking WHERE they diverge through timing: every
// byte of an equal-length pair is compared, with no early exit. Two honest
// limits — the length difference is still observable (unavoidable without
// hashing, and it only tells an attacker the token's length), and this is JS on
// V4, so "constant time" is best-effort: the interpreter makes no such
// guarantee. It removes the trivially exploitable prefix oracle; do not treat it
// as a cryptographic primitive.
function constantTimeEqual(a, b) {
    if (a.length !== b.length) return false;
    var diff = 0;
    for (var i = 0; i < a.length; i++)
        diff |= (a.charCodeAt(i) ^ b.charCodeAt(i));
    return diff === 0;
}

// Is `origin` the page this very server served, reached by an address no DNS
// rebinding can forge? Same-origin means the Origin's host[:port] equals the
// request's Host header — but a rebinding attack makes exactly that true for an
// attacker's NAME (evil.example resolves to the device, so Origin and Host both
// say evil.example). It cannot make the Host an IP literal or `localhost`: the
// browser sends the hostname from the page URL. So only those count as
// self-evidently same-origin; a device reached by name (cm4.local) must be put
// on QOREJS_ALLOW_ORIGIN explicitly.
function sameOriginLiteral(origin, hostHeader) {
    var m = /^[a-z][a-z0-9+.-]*:\/\/([^/]+)$/i.exec(origin);
    if (!m || !hostHeader) return false;
    var authority = m[1].toLowerCase();
    if (authority !== String(hostHeader).toLowerCase()) return false;
    var hostname = authority.charAt(0) === "["
        ? authority.slice(1, authority.indexOf("]"))            // [v6]:port
        : authority.replace(/:\d+$/, "");
    return hostname === "localhost"
        || /^\d{1,3}(\.\d{1,3}){3}$/.test(hostname)
        || hostname.indexOf(":") >= 0;                          // an IPv6 literal
}

// The gate is installed on every host, even with no knobs set, for ONE rule: a
// browser peer from a FOREIGN origin is refused. Without it, any web page the
// operator happens to visit can open a WebSocket to a LAN device and drive it
// (cross-site WebSocket hijacking) — the browser is the pivot onto a network
// the attacker cannot reach. A peer that sends no Origin (every qorejs client)
// is untouched. Returns true only when a real admission gate (token or
// allow-list) is configured — the hosts warn on `false`.
function installAuth(server, warn) {
    var token   = Sys.getenv("QOREJS_REMOTE_TOKEN");
    var origins = (Sys.getenv("QOREJS_ALLOW_ORIGIN") || "").split(",")
                    .map(function (s) { return s.trim(); })
                    .filter(function (s) { return s.length > 0; });

    server.setWebSocketAuth(function (req) {
        var h = req.headers || {};
        // Header names are case-insensitive on the wire; normalize once.
        var got = {};
        for (var k in h) got[String(k).toLowerCase()] = h[k];

        var origin = got["origin"] || "";
        // A browser on the device's own page, addressed by IP literal or
        // localhost: always allowed (Origin-wise — a token still applies).
        var ownPage = origin && sameOriginLiteral(origin, got["host"]);
        if (origin && !ownPage && !token && origins.length === 0) {
            if (warn) warn("refused upgrade: foreign origin " + origin +
                           " (add it to QOREJS_ALLOW_ORIGIN to allow it)");
            return { status: 403, reason: "origin not allowed" };
        }
        // A PRESENT origin must be listed — but ONLY when a list exists. With no
        // QOREJS_ALLOW_ORIGIN the list is not "deny everything", it is "this
        // knob is not in use": an Origin-sending peer (some non-browser
        // WebSocket libraries send one) is then authorized by its token alone.
        // Note this does NOT make token auth usable from a BROWSER: the
        // browser WebSocket API cannot set an Authorization header on the
        // handshake, so a browser can only pass this gate when no token is
        // configured (allow-list only). Browser auth needs a cookie policy —
        // see plans/wui.md §9.9a.
        // An ABSENT origin is only tolerated when a token is in force — the
        // token is then what authenticates the peer, and a qorejs client (which
        // sends no Origin) still gets in. With an allow-list as the ONLY gate,
        // omitting the header would otherwise bypass it entirely, which is
        // exactly the request a curl/script peer makes.
        if (origin && origins.length > 0) {
            if (!ownPage && origins.indexOf(origin) < 0) {
                if (warn) warn("refused upgrade: origin " + origin);
                return { status: 403, reason: "origin not allowed" };
            }
        } else if (origins.length > 0 && !token) {
            if (warn) warn("refused upgrade: no origin header");
            return { status: 403, reason: "origin required" };
        }
        if (token) {
            var auth = got["authorization"] || "";
            var want = "Bearer " + token;
            if (!constantTimeEqual(auth, want)) {
                if (warn) warn("refused upgrade: bad or missing token");
                return { status: 401, reason: "unauthorized" };
            }
        }
        return true;
    });
    return !!token || origins.length > 0;
}

// ------------------------------------------------------------------ identity --

// Per-peer authorization is layered ON TOP of the upgrade gate (installAuth):
// admission answers "may this peer open a socket"; identity answers "who is it
// and what may it touch". The credential traverses the application channel as a
// `hello` frame (plans/remote-authz.md §2), not the upgrade verdict — correlating
// the two needs C++ this layer can simply not need.
//
// Deployment supplies the role (principal → role); the document supplies the
// rule (member → required role, via its `_acl`). For v1 principal == role (flat
// roles, compared by name): a token names the principal and that name IS the one
// role it holds. The legacy single QOREJS_REMOTE_TOKEN, when it is set BESIDE
// multi-principal config, is admitted here as the "@" full-surface principal
// (bypasses `_acl`) — without it the upgrade gate (which knows only that token)
// would admit the legacy peer and then the hello table would reject it, locking
// out the one configuration that has both a gate and roles.
//
//   QOREJS_REMOTE_TOKENS='admin:s3cr3t,ops:0psT0ken,ro:public'   env, principal:credential
//   QOREJS_REMOTE_ACL=/etc/qorejs/device-acl.json                 JSON, supersedes env:
//        { "admin": {"token":"s3cr3t","log":["*"],"src":true},
//          "ops":   {"token":"0psT0ken","log":["net","ops.*"]},
//          "ro":    {"token":"public"} }
// `log` = category globs the principal may subscribe to (absent ⇒ none); `src`
// grants the source-serving capability (absent ⇒ false).
//
// Returns { configured, byToken, error }. `configured` is true only when one of
// the two multi-principal knobs is set — the legacy single token does NOT set it
// on its own, so the host's hello/projection path stays off and today's behavior
// holds. `warn` (optional) reports a malformed entry: a typo'd principal must be
// visible at startup, not silently absent for the lifetime of the deployment.
//
// `byToken` is a NULL-PROTOTYPE object on purpose. A peer's token is the lookup
// KEY, so on a plain `{}` a token of "constructor"/"toString"/"__proto__" hits an
// inherited Object.prototype member: the lookup returns a truthy function, the
// peer is welcomed with an undefined role, its hello timeout is cleared and its
// log backend is attached with an undefined (⇒ unrestricted) grant. Callers must
// still go through lookupPrincipal, which re-checks ownership and shape.
function loadPrincipals(warn) {
    var byToken = Object.create(null);
    function note(msg) { if (warn) warn(msg); }
    function admitLegacy(configured) {
        // Only meaningful beside multi-principal config: alone, the legacy token
        // leaves `configured` false and the whole identity layer off.
        if (!configured) return;
        var legacy = Sys.getenv("QOREJS_REMOTE_TOKEN");
        if (!legacy) return;
        if (byToken[legacy]) return;     // also named in the table — that wins
        byToken[legacy] = { principal: "@", role: "@", logGrant: null, src: true, doc: null };
    }
    var aclFile = Sys.getenv("QOREJS_REMOTE_ACL");
    if (aclFile) {
        var f = new QFile(aclFile);
        if (!f.open(QIODevice.ReadOnly))
            return { configured: false, byToken: byToken,
                     error: "cannot read QOREJS_REMOTE_ACL: " + aclFile };
        var raw = String(f.readAll());
        f.close();
        var doc;
        try { doc = JSON.parse(raw); }
        catch (e) { return { configured: false, byToken: byToken,
                             error: "QOREJS_REMOTE_ACL is not valid JSON: " + e.message }; }
        for (var principal in doc) {
            var entry = doc[principal];
            var cred = (entry && typeof entry === "object") ? entry.token : entry;
            if (!cred) {
                note("QOREJS_REMOTE_ACL: principal '" + principal +
                     "' has no token — ignored");
                continue;
            }
            byToken[String(cred)] = {
                principal: principal, role: principal,
                logGrant: (entry && Array.isArray(entry.log)) ? entry.log : [],
                src: !!(entry && entry.src),
                // The SCREEN seam's principal→document map (§6 knob 2); the
                // STATE seam does not read it. null ⇒ argv-doc fallback.
                doc: (entry && entry.doc) ? entry.doc : null
            };
        }
        admitLegacy(true);
        return { configured: true, byToken: byToken, error: null };
    }
    var list = Sys.getenv("QOREJS_REMOTE_TOKENS") || "";
    if (list.length) {
        list.split(",").forEach(function (pair) {
            pair = pair.trim();
            if (!pair) return;
            var c = pair.indexOf(":");
            if (c <= 0) {                  // no principal half — skip, do not fail the host
                note("QOREJS_REMOTE_TOKENS: malformed entry '" + pair +
                     "' (want principal:credential) — ignored");
                return;
            }
            var principal = pair.slice(0, c);
            var cred = pair.slice(c + 1);
            if (!cred.length) {
                note("QOREJS_REMOTE_TOKENS: principal '" + principal +
                     "' has an empty credential — ignored");
                return;
            }
            byToken[cred] = { principal: principal, role: principal, logGrant: [], src: false, doc: null };
        });
        admitLegacy(true);
        return { configured: true, byToken: byToken, error: null };
    }
    return { configured: false, byToken: byToken, error: null };
}

// The ONLY way to resolve a peer-supplied token. Own-property lookup (never an
// inherited Object.prototype member, see loadPrincipals) plus a shape check, so
// nothing downstream can end up with an undefined role or an undefined — i.e.
// unrestricted — log grant. Returns the entry or null.
function lookupPrincipal(byToken, token) {
    if (typeof token !== "string" || !token.length) return null;
    if (!Object.prototype.hasOwnProperty.call(byToken, token)) return null;
    var e = byToken[token];
    if (!e || typeof e.role !== "string" || typeof e.principal !== "string") return null;
    return e;
}

// ----------------------------------------------------------------------- log --

// The category a record logged BY THIS HOST lands in. Not "default": a qrc-
// embedded host's records are filed under the host file's stem by inference
// (quirk #35), so discover it instead of hardcoding a name a rename would break.
// `probe` MUST be a closure defined in the CALLING file — the category is
// inferred from the emitting frame's source (quirk #35), so a probe emitted from
// THIS file would discover "remote-shared" and mute the wrong category, letting
// the caller's narration onto the wire. That is not theoretical: it is exactly
// what the extraction of this function broke first time round.
function discoverOwnCategory(probe) {
    Log.muteChain(true);             // the probe must not reach the terminal
    probe();                         // one record, into the ring
    Log.muteChain(false);
    var h = Log.history();
    var tail = h[h.length - 1];
    return tail ? tail.category : "default";
}

// Keep a backend from shipping this host's own narration (frame echoes name
// methods, arguments and paths) — and from feeding back, one record per hop.
function muteOwn(backend, ownCategory) {
    backend.setFilter(ownCategory, "off");
    backend.setFilter("default", "off");
}

// A category glob → anchored RegExp. "*" alone is the wildcard; we do not borrow
// Qt's full regex syntax (the keys are operator-chosen category names). Every
// other regex metacharacter is escaped — `.` above all, since it is the ONE that
// occurs in a normal category name ("ops.net"): unescaped it matches any
// character, so the grant would silently cover "opsXnet" too. Over-deny is safe,
// over-grant is the leak.
function grantGlobToRegex(g) {
    var s = "";
    for (var i = 0; i < g.length; i++) {
        var ch = g.charAt(i);
        if (ch === "*") s += ".*";
        else if (".+?^${}()|[]\\/".indexOf(ch) >= 0) s += "\\" + ch;
        else s += ch;
    }
    return new RegExp("^" + s + "$");
}

// Does `grant` (an array of category globs, or null/undefined = unrestricted)
// cover a peer-requested filter key? "*" in the grant allows everything; else a
// key is covered only if some grant glob matches it. A peer key that is broader
// than the grant ("*" or "ops.*" when only "ops.net" is granted) is NOT covered
// and must be forced off — over-deny is safe, under-deny is the leak (§4.4).
function grantAllows(grant, key) {
    if (!grant) return true;                       // null/undefined ⇒ unrestricted
    if (grant.indexOf("*") >= 0) return true;
    for (var i = 0; i < grant.length; i++)
        if (grantGlobToRegex(grant[i]).test(key)) return true;
    return false;
}

// Attach a per-peer log backend that frames records onto `send(text)`. Returns
// the backend (hand it to Log.removeBackend when the peer goes). `grant` is the
// principal's category grant (null ⇒ unrestricted; [] ⇒ nothing).
function attachLogBackend(peer, send, ownCategory, grant) {
    var b = Log.callbackBackend(function (rec) {
        if (peer.closed || peer.sendingLog) return;
        peer.sendingLog = true;      // a failing send warns -> would re-enter
        try { send(JSON.stringify({ t: "log", rec: rec })); } catch (e) {}
        peer.sendingLog = false;
    });
    muteOwn(b, ownCategory);
    // A named principal (grant not null, no "*") sees nothing until it narrows
    // to a granted category — the process default would otherwise reach it.
    if (grant && grant.indexOf("*") < 0) b.setDefaultLevel("off");
    Log.addBackend(b);
    return b;
}

// Apply a client's {t:"logfilter"} subscription to its own backend. Filters are
// ADDITIVE and an exact key beats a mute, so the self-mute is re-asserted LAST —
// a peer must not be able to un-mute what the host chose not to publish. The
// `grant` (the principal's category grant, or null) is enforced AFTER that: any
// peer-requested key the grant does not cover is forced off, and the default is
// forced off unless the grant is "*", so the subscription can only narrow what
// the principal was already allowed (§4.4).
function applyLogFilter(backend, frame, ownCategory, grant) {
    if (!backend) return;
    backend.clearFilters();
    if (frame["default"]) backend.setDefaultLevel(frame["default"]);
    var f = frame.filters || {};
    for (var k in f) backend.setFilter(k, f[k]);
    muteOwn(backend, ownCategory);
    if (grant) {
        if (grant.indexOf("*") < 0) backend.setDefaultLevel("off");
        for (var k2 in f)
            if (!grantAllows(grant, k2)) backend.setFilter(k2, "off");
    }
}

// Client side: a record from the OTHER process enters this one's dispatch plane
// (ring, backends, LogView) under a prefixed category, so `dev.*` addresses the
// whole remote half in one filter key.
function injectRemoteRecord(rec, prefix) {
    Log.inject({ level: rec.level, category: (prefix || "dev.") + rec.category,
                 file: rec.file, line: rec.line, time: rec.time, msg: rec.msg });
}

module.exports = {
    listenOn: listenOn,
    clientOptions: clientOptions,
    installAuth: installAuth,
    loadPrincipals: loadPrincipals,
    lookupPrincipal: lookupPrincipal,
    grantAllows: grantAllows,
    discoverOwnCategory: discoverOwnCategory,
    muteOwn: muteOwn,
    attachLogBackend: attachLogBackend,
    applyLogFilter: applyLogFilter,
    injectRemoteRecord: injectRemoteRecord
};
