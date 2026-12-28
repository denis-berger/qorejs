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

// A serve host's "[host:]port" -> {host, port}, or null when it is not one. An
// IPv6 address may stand in brackets ([::1]:4242); `host` comes back without
// them, as listen() wants it — urlHost() puts them back for anything printed.
function parseBind(bind) {
    var m = /^(?:(.*):)?(\d+)$/.exec(bind);
    if (!m || Number(m[2]) > 65535) return null;         // port 0 = ephemeral
    var bare = m[1] === undefined;
    return { host: bare ? "0.0.0.0" : m[1].replace(/^\[(.*)\]$/, "$1"), port: Number(m[2]) };
}
function urlHost(host) {
    return host.indexOf(":") >= 0 ? "[" + host + "]" : host;
}

// A document path -> the URL to load it from: absolute as is, else against the
// CWD; a resource (qrc:/, :/) stays one. `%`, `#` and `?` mean something in a
// URL, so a path that contains one must have it escaped.
function docUrl(name) {
    if (name.indexOf("qrc:") === 0) return name;
    if (name.indexOf(":/") === 0) return "qrc" + name;
    var abs = (name.charAt(0) === "/") ? name : new QDir(name).absolutePath();
    return "file://" + abs.replace(/[%#?]/g, encodeURIComponent);
}

// Bind `server` (a Qore.HttpServer) with TLS when QOREJS_TLS_CERT + _KEY are
// set, plain otherwise. Returns {port, scheme, error}; port 0 means it is not
// listening, and `error` says why when that is not the bind itself. Only one of
// the two set is such an error: the operator asked for TLS, so plain ws is not
// an answer.
function listenOn(server, host, port) {
    var certFile = Sys.getenv("QOREJS_TLS_CERT");
    var keyFile  = Sys.getenv("QOREJS_TLS_KEY");
    if (!certFile !== !keyFile)
        return { port: 0, scheme: "",
                 error: certFile ? "QOREJS_TLS_CERT is set but QOREJS_TLS_KEY is not"
                                 : "QOREJS_TLS_KEY is set but QOREJS_TLS_CERT is not" };
    if (certFile && keyFile) {
        return { port: server.listenTls(certFile, keyFile, host, port,
                                        Sys.getenv("QOREJS_TLS_KEY_ALGO") || "rsa",
                                        Sys.getenv("QOREJS_TLS_PASS") || ""),
                 scheme: "wss" };
    }
    return { port: server.listen(host, port), scheme: "ws" };
}

// ------------------------------------------------------- behind a web server --

// A browser host behind Apache or nginx (plans/033-wui-web-app.md §5.1): the
// browser talks to the web server, which ends TLS and forwards the rest.
//
//   QOREJS_PUBLIC_URL     the address browsers use, e.g. https://app.example.com.
//                         Its origin counts as listed on QOREJS_ALLOW_ORIGIN;
//                         https makes every cookie `Secure`, although this
//                         listener is plain http.
//   QOREJS_TRUSTED_PROXY  comma-separated addresses whose X-Forwarded-For is
//                         believed. Not even loopback is one by itself: any
//                         local process could send the header.
//   QOREJS_PROXY_USER_HEADER   the header in which the web server says who has
//                         logged in there, e.g. X-Remote-User (proxyLogins
//                         below). For --serve-web.
//
// null when unset, { error } for one that is of no use, else { url, origin, https }.
function publicUrl() {
    var text = Sys.getenv("QOREJS_PUBLIC_URL").trim();
    if (!text) return null;
    var m = /^(https?):\/\/([a-z0-9]([a-z0-9.-]*[a-z0-9])?|\[[0-9a-f:.]+\])(:\d{1,5})?(\/[^?#]*)?$/i.exec(text);
    if (!m) return { error: "QOREJS_PUBLIC_URL is not an http(s) address: " + text };
    if (m[5] && m[5] !== "/")
        return { error: "QOREJS_PUBLIC_URL has a path (" + m[5] + "), which is not supported:" +
                        " give the application a host name of its own" };
    // The origin as a browser writes it: lowercase, no default port.
    var scheme = m[1].toLowerCase(), port = m[4] || "";
    if (port === (scheme === "https" ? ":443" : ":80")) port = "";
    var origin = scheme + "://" + m[2].toLowerCase() + port;
    return { url: origin + "/", origin: origin, https: scheme === "https" };
}

function isAddress(s) {
    var v4 = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/.exec(s);
    if (v4) return v4.slice(1).every(function (n) { return Number(n) <= 255; });
    return /^[0-9a-f:]*:[0-9a-f:]*:[0-9a-f:.]*$/.test(s);
}

// One spelling per address: IPv4-mapped IPv6 unwrapped, no zone, no brackets.
function plainAddress(s) {
    return String(s || "").trim().toLowerCase().replace(/^\[(.*)\]$/, "$1").replace(/%.*$/, "")
                          .replace(/^::ffff:(?=\d+\.)/, "");
}

function trustedProxies() {
    return Sys.getenv("QOREJS_TRUSTED_PROXY").split(",").map(plainAddress)
              .filter(function (s) { return s.length > 0; });
}

function proxyUserHeader() {
    return Sys.getenv("QOREJS_PROXY_USER_HEADER").trim();
}

// What is wrong with these settings, or "". A host asks before it listens: a
// proxy given by name would never match and never be missed. `takesUser`: this
// host knows QOREJS_PROXY_USER_HEADER. One that does not must not start with it,
// since whoever set it believes that there is a login.
function proxyError(takesUser) {
    var pub = publicUrl();
    if (pub && pub.error) return pub.error;
    var bad = trustedProxies().filter(function (a) { return !isAddress(a); });
    if (bad.length) return "QOREJS_TRUSTED_PROXY takes IP addresses, not \"" + bad[0] + "\"";
    var user = proxyUserHeader();
    if (!user) return "";
    if (!takesUser) return "QOREJS_PROXY_USER_HEADER works with --serve-web only";
    if (!/^[a-z0-9_-]+$/i.test(user)) return "QOREJS_PROXY_USER_HEADER is not the name of a header: " + user;
    if (!trustedProxies().length)
        return "QOREJS_PROXY_USER_HEADER needs QOREJS_TRUSTED_PROXY, the address of the web server:" +
               " from anybody else the header is only a claim";
    var tokens = ["QOREJS_REMOTE_TOKEN", "QOREJS_REMOTE_TOKENS", "QOREJS_REMOTE_ACL"]
        .filter(function (name) { return !!Sys.getenv(name); });
    return tokens.length ? "QOREJS_PROXY_USER_HEADER and " + tokens[0] + " exclude each other:" +
                           " either the web server does the login, or this host" : "";
}

// Who sent a request that arrived from `peer` with these (lowercased) headers?
// Every proxy appends the address it was called from, so the list is read from
// its end, as long as the one who wrote the entry is trusted. What stands left
// of that is the client's own claim.
function clientAddress(peer, got) {
    var trusted = trustedProxies(), at = plainAddress(peer);
    if (trusted.indexOf(at) < 0) return String(peer || "");
    var hops = String(got["x-forwarded-for"] || "").split(",").map(plainAddress);
    for (var i = hops.length - 1; i >= 0 && isAddress(hops[i]); i--) {
        at = hops[i];
        if (trusted.indexOf(at) < 0) break;
    }
    return at;
}

// The same for an accepted socket. A BLE peer (ble-seam.js) has no headers.
function socketAddress(ws) {
    return clientAddress(ws.peerAddress ? ws.peerAddress() : "?",
                         lowerHeaders(ws.requestHeaders ? ws.requestHeaders() : null));
}

// Do browsers reach this listener over TLS, its own or the web server's?
function servedSecurely(listener) {
    var pub = publicUrl();
    return pub ? pub.https : listener.scheme === "wss";
}

// The address to give to a person.
function pageUrl(host, listener) {
    var pub = publicUrl();
    if (pub) return pub.url;
    return (listener.scheme === "wss" ? "https" : "http") + "://" +
           (host === "0.0.0.0" || host === "::" ? "<this-host>" : urlHost(host)) + ":" + listener.port + "/";
}

function isLoopback(host) {
    return host === "localhost" || host === "::1" || /^127\./.test(host);
}

// What to tell whoever starts a host with QOREJS_PUBLIC_URL.
function warnAboutProxy(host, log) {
    var pub = publicUrl();
    if (!pub) return;
    if (!isLoopback(host))
        log("⚠ listening on " + (host || "every address") + ": whoever reaches this port goes around",
            pub.origin + " (listen on 127.0.0.1, or let only the web server through)");
    if (!trustedProxies().length)
        log("⚠ QOREJS_TRUSTED_PROXY is not set: all visitors of", pub.origin,
            "count as one client");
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
// self-evidently same-origin — plus the device's own mDNS name(s)
// (ownMdnsName, avahiHostName); any other name (cm4.lan) must be put on
// QOREJS_ALLOW_ORIGIN explicitly.
function sameOriginLiteral(origin, hostHeader) {
    var m = /^[a-z][a-z0-9+.-]*:\/\/([^/]+)$/i.exec(origin);
    if (!m || !hostHeader) return false;
    var authority = m[1].toLowerCase();
    if (authority !== String(hostHeader).toLowerCase()) return false;
    return literalAuthority(authority);
}

// Is host[:port] an IP literal, localhost or this device's own `.local` name —
// a name no DNS rebinding can forge?
function literalAuthority(authority) {
    var hostname = authority.charAt(0) === "["
        ? authority.slice(1, authority.indexOf("]"))            // [v6]:port
        : authority.replace(/:\d+$/, "");
    return hostname === "localhost"
        || /^\d{1,3}(\.\d{1,3}){3}$/.test(hostname)
        || hostname.indexOf(":") >= 0                           // an IPv6 literal
        || ownMdnsNames().indexOf(hostname) >= 0;
}

// `<hostname>.local`, the name Avahi announces for this device (first label of
// the hostname, lowercased). Rebinding needs an attacker who controls the
// name's resolution; `.local` resolves only by multicast on the link (RFC
// 6762), never from public DNS, so a remote page cannot own it. A peer that
// can answer mDNS on the link is already on the LAN and reaches the device
// directly — trusting the name adds nothing it could not do before, exactly as
// listing it on QOREJS_ALLOW_ORIGIN did.
function ownMdnsName() {
    var h = String(Sys.hostname() || "").toLowerCase().split(".")[0];
    return h ? h + ".local" : "";
}

// ...and the name Avahi ACTUALLY answers for, when they differ. Two devices
// with one host name on a LAN: Avahi renames the second's host (`cm4-2.local`)
// without touching the kernel's — the page is then reached by a name the rule
// above does not know, and refused as foreign. So the host name is asked of
// Avahi itself (Server.GetHostNameFqdn) — asynchronously, never on the request
// path: a hung avahi-daemon must not hang the gate. Learned at start and
// re-asked at most every MDNS_NAME_TTL ms (sooner after Avahi is seen running
// again — a restart or host-name change), and only while the gate is in use.
var MDNS_NAME_TTL = 30000;
var avahiName = { name: "", at: -1, pending: false };

function avahiHostName() {
    var D;
    try { D = require('qore:dbus'); }
    catch (e) { return; }
    avahiName.pending = true;
    var srv = new D.QDBusInterface("org.freedesktop.Avahi", "/",
                                   "org.freedesktop.Avahi.Server", "system");
    srv.callAsync("GetHostNameFqdn", [], function (args, err) {
        avahiName.pending = false;
        // Accept only `<label>.local` (a trailing dot is Avahi's to add): the
        // argument for trusting the name is that it resolves by multicast on
        // the link, true for no other domain.
        var fqdn = !err && args && String(args[0] || "").toLowerCase().replace(/\.$/, "");
        avahiName.name = /^[a-z0-9]([a-z0-9-]*[a-z0-9])?\.local$/.test(fqdn || "")
            ? fqdn : "";
    });
}

function ownMdnsNames() {
    var own = ownMdnsName();
    var names = own ? [own] : [];
    if (avahiName.name && names.indexOf(avahiName.name) < 0) names.push(avahiName.name);
    var now = Date.now();
    if (!avahiName.pending && (now < avahiName.at || now - avahiName.at >= MDNS_NAME_TTL)) {
        avahiName.at = now;
        avahiHostName();
    }
    return names;
}

// Avahi is (again) running: its host name may have changed meanwhile — ask
// again on the next check instead of after the TTL.
function forgetAvahiHostName() {
    avahiName.at = -1;
}

// May a page REQUEST (a navigation: no Origin header) be answered with the
// document's own content? Same reasoning as sameOriginLiteral, for the Host
// header alone: a rebinding attacker's page reads whatever its same-origin
// fetch of http://evil.example:port/ returns, and that request carries
// `Host: evil.example`. Served by IP literal, localhost, or a host named on
// QOREJS_ALLOW_ORIGIN — anything else gets the empty shell, whose content
// then arrives over the (Origin-checked) WebSocket. (plans/020-wui.md §9.13b)
function trustedHost(got) {
    var host = String(got["host"] || "").toLowerCase();
    if (!host) return false;
    if (literalAuthority(host)) return true;
    return allowedOrigins().some(function (o) {
        var m = /^[a-z][a-z0-9+.-]*:\/\/([^/]+)$/i.exec(o);
        return !!m && m[1].toLowerCase() === host;
    });
}

// QOREJS_ALLOW_ORIGIN, parsed, and the origin of QOREJS_PUBLIC_URL. Read per
// call (cheap) so the gate and the session layer can never disagree about the list.
function allowedOrigins() {
    var list = (Sys.getenv("QOREJS_ALLOW_ORIGIN") || "").split(",")
                 .map(function (s) { return s.trim(); })
                 .filter(function (s) { return s.length > 0; });
    var pub = publicUrl();
    if (pub && pub.origin && list.indexOf(pub.origin) < 0) list.push(pub.origin);
    return list;
}

// Header names are case-insensitive on the wire; every policy here reads a
// lowercased copy.
function lowerHeaders(h) {
    var got = {};
    for (var k in (h || {})) got[String(k).toLowerCase()] = h[k];
    return got;
}

// May a BROWSER request carrying this (lowercased) header set act on this
// device? Its Origin must be present, and be the device's own page (by IP
// literal / localhost — see sameOriginLiteral) or on the allow-list. Used for
// everything a cookie authenticates: the upgrade, login, logout.
function browserOriginOk(got) {
    var origin = got["origin"] || "";
    if (!origin) return false;
    return sameOriginLiteral(origin, got["host"]) || allowedOrigins().indexOf(origin) >= 0;
}

// The gate is installed on every host, even with no knobs set, for ONE rule: a
// browser peer from a FOREIGN origin is refused. Without it, any web page the
// operator happens to visit can open a WebSocket to a LAN device and drive it
// (cross-site WebSocket hijacking) — the browser is the pivot onto a network
// the attacker cannot reach. A peer that sends no Origin (every qorejs client)
// is untouched. Returns true only when a real admission gate (token or
// allow-list) is configured — the hosts warn on `false`.
//
// `sessions` (optional, from webSessions below) adds the BROWSER credential: a
// session cookie issued by the host's login route. A browser cannot send an
// Authorization header on a WebSocket handshake, so on a host with any
// credential configured the cookie is how a browser gets in — accepted only
// alongside an acceptable Origin (a cookie rides every request the browser
// makes to this host, whoever's page made it; SameSite=Strict is the first line,
// the Origin check the second). On such a host a browser WITHOUT a valid
// session is refused here (401), before any socket exists — its client probes
// /_qore/session to tell that apart from a device that is simply down.
//
// `helloIdentifies` (the state seam only, whose protocol has an in-band
// `hello`): a browser from an EXPLICITLY allow-listed foreign Origin may pass
// without a session and identify by `hello` instead — the wasm client
// (plans/027-wui-local-home.md §6) is such a browser, with a token in hand. Safe
// against hijacking because the hello token, unlike a cookie, is never sent
// on a page's behalf. The device's own page is not exempt: it keeps the
// refuse-then-login flow. Never pass it from a host without `hello`.
function installAuth(server, warn, sessions, helloIdentifies) {
    var token   = Sys.getenv("QOREJS_REMOTE_TOKEN");
    var origins = allowedOrigins();
    ownMdnsNames();   // ask Avahi for the host name now, not at the first request

    server.setWebSocketAuth(function (req) {
        var got = lowerHeaders(req.headers);

        var origin = got["origin"] || "";
        // The login of the web server in front comes with every request of the
        // browser, whoever's page made it, as a cookie does. So the Origin has to be
        // right, and there is no other way in.
        if (sessions && sessions.byProxy) {
            if (!browserOriginOk(got)) {
                if (warn) warn("refused upgrade: " + (origin ? "origin " + origin : "no origin header"));
                return { status: 403, reason: "origin not allowed" };
            }
            if (!sessions.whoIs(req.remoteAddress, got)) {
                if (warn) warn("refused upgrade: " + sessions.refusal(req.remoteAddress, got));
                return { status: 401, reason: "unauthorized" };
            }
            return true;
        }
        // A browser on the device's own page, addressed by IP literal or
        // localhost: always allowed (Origin-wise — a credential still applies).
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
        // A BROWSER cannot use the token (no Authorization header on a WebSocket
        // handshake); it authenticates by session cookie instead (below).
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
        // The cookie counts only from an acceptable Origin — never from a
        // foreign page (which a token-only host otherwise lets through to the
        // Bearer check) and never from an Origin-less peer.
        var session = (sessions && sessions.enabled && browserOriginOk(got))
            ? sessions.whoIs(req.remoteAddress, got) : null;
        if (token) {
            var auth = got["authorization"] || "";
            var want = "Bearer " + token;
            if (!constantTimeEqual(auth, want) && !session) {
                if (warn) warn("refused upgrade: bad or missing token");
                return { status: 401, reason: "unauthorized" };
            }
        } else if (sessions && sessions.enabled && origin && !session) {
            // A per-principal host with no legacy token: a qorejs peer (no
            // Origin) identifies by `hello` behind this gate, and so may a
            // browser the operator allow-listed (helloIdentifies, above). Any
            // other browser has no token to say hello with — its identity IS
            // the cookie.
            if (helloIdentifies && !ownPage && origins.indexOf(origin) >= 0)
                return true;
            if (warn) warn("refused upgrade: browser with no valid session (" + origin + ")");
            return { status: 401, reason: "login required" };
        }
        return true;
    });
    return !!token || origins.length > 0;
}

// --------------------------------------------------------------- web session --

// Browser sessions (plans/020-wui.md §9.9a): a login route trades a credential the
// deployment already knows (a QOREJS_REMOTE_TOKENS/ACL token, or the legacy
// QOREJS_REMOTE_TOKEN as the full-surface "@") for an HttpOnly cookie, so the
// token never has to live where page script can read it.
//
// Cookie value: v1.<principal, URI-encoded>.<expiry, epoch s>.<mac>
//   mac = HMAC-SHA256(key, "v1\n" + principal + "\n" + expiry + "\n" + token)
// The principal's CURRENT token is folded into the MAC, so rotating a token (a
// restart with new config) also kills every cookie issued against the old one;
// dropping a principal kills them by lookup. `key` is QOREJS_WEB_SECRET if set
// (sessions then survive a restart), else 32 random bytes per process (a device
// restart logs every browser out — the page shows its login form again).
//
// The cookie NAME carries the port: browsers scope cookies by host, not port, so
// two devices behind one address would otherwise overwrite each other's session.
//
// A session is checked when a socket OPENS. An open socket outlives the
// cookie's expiry (and a logout in another tab); the next reconnect is what
// asks again.
//
//   QOREJS_WEB_SECRET        HMAC key (string); default random per process
//   QOREJS_WEB_SESSION_TTL   cookie lifetime in seconds (default 43200 = 12 h)
function webSessions(principalSet) {
    // principal -> [{ entry, token }], one per credential: a principal may hold
    // several (two operators, a token being rotated). Null-prototype +
    // own-property lookups, for the reason loadPrincipals spells out (the
    // principal name comes off a peer-supplied cookie).
    var byPrincipal = Object.create(null);
    var count = 0;
    function admit(entry, token) {
        if (!byPrincipal[entry.principal]) byPrincipal[entry.principal] = [];
        byPrincipal[entry.principal].push({ entry: entry, token: token });
        count++;
    }
    if (principalSet && principalSet.configured) {
        for (var tok in principalSet.byToken) admit(principalSet.byToken[tok], tok);
    } else {
        var legacy = Sys.getenv("QOREJS_REMOTE_TOKEN");
        if (legacy)
            admit({ principal: "@", role: "@", logGrant: null, src: true, doc: null }, legacy);
    }

    var secret = Sys.getenv("QOREJS_WEB_SECRET");
    var key = secret ? secret : Bytes.toHex(Crypto.randomBytes(32));
    var ttl = parseInt(Sys.getenv("QOREJS_WEB_SESSION_TTL") || "43200", 10);
    if (!(ttl > 0)) ttl = 43200;

    var port = 0, secure = false;

    function name() { return "qore_session_" + port; }
    function mac(principal, exp, token) {
        return QMessageAuthenticationCode.hashHex(
            "v1\n" + principal + "\n" + exp + "\n" + token, key, QCryptographicHash.Sha256);
    }
    function cookieValue(header) {
        if (!header) return "";
        var parts = String(header).split(";");
        for (var i = 0; i < parts.length; i++) {
            var p = parts[i].trim();
            var eq = p.indexOf("=");
            if (eq > 0 && p.slice(0, eq) === name()) return p.slice(eq + 1);
        }
        return "";
    }
    function attrs(maxAge) {
        return "; Path=/; HttpOnly; SameSite=Strict; Max-Age=" + maxAge +
               (secure ? "; Secure" : "");
    }

    return {
        // Any credential configured ⇒ a browser needs a session. None ⇒ the
        // device is open to whoever reaches it, and login has nothing to check.
        enabled: count > 0,
        ttl: ttl,
        setListener: function (p, isSecure) { port = p; secure = !!isSecure; },

        // A presented credential -> { entry, setCookie } or null.
        login: function (token) {
            if (typeof token !== "string" || !token.length) return null;
            for (var principal in byPrincipal) {
                var rec = byPrincipal[principal].filter(function (r) {
                    return constantTimeEqual(token, r.token);
                })[0];
                if (!rec) continue;
                var exp = Math.floor(Date.now() / 1000) + ttl;
                var v = "v1." + encodeURIComponent(principal) + "." + exp + "." +
                        mac(principal, exp, rec.token);
                return { entry: rec.entry, setCookie: name() + "=" + v + attrs(ttl) };
            }
            return null;
        },

        // A request's Cookie header -> the principal entry, or null.
        verify: function (cookieHeader) {
            var v = cookieValue(cookieHeader);
            if (!v) return null;
            // Split from the right: the MAC and expiry are fixed-shape, the
            // principal may itself contain dots.
            var m = v.lastIndexOf("."), x = v.lastIndexOf(".", m - 1);
            if (v.slice(0, 3) !== "v1." || x < 3 || m < 0) return null;
            var principal;
            try { principal = decodeURIComponent(v.slice(3, x)); } catch (e) { return null; }
            var exp = v.slice(x + 1, m), got = v.slice(m + 1);
            if (!/^\d+$/.test(exp) || Number(exp) <= Date.now() / 1000) return null;
            if (!Object.prototype.hasOwnProperty.call(byPrincipal, principal)) return null;
            var rec = byPrincipal[principal].filter(function (r) {
                return constantTimeEqual(got, mac(principal, exp, r.token));
            })[0];
            return rec ? rec.entry : null;
        },

        // Who sent a request that arrived from `peer` with these (lowercased)
        // headers? The principal entry, or null.
        whoIs: function (peer, got) { return this.verify(got["cookie"]); },

        clearCookie: function () { return name() + "=" + attrs(0); }
    };
}

// The login of the web server in front (plans/033-wui-web-app.md §5.4), in place of
// webSessions(): Apache or nginx has found out who it is and says so in a header,
// QOREJS_PROXY_USER_HEADER. null when that is not set.
//
// The header counts only from a peer on QOREJS_TRUSTED_PROXY. A request without a
// name is refused and never anonymous. The web server has to SET the header: one
// that adds its own beside what the visitor sent makes a list of two, and since a
// list looks like a name with a comma, such a name is refused as well.
function proxyLogins() {
    var header = proxyUserHeader();
    if (!header) return null;
    function look(peer, got) {
        if (trustedProxies().indexOf(plainAddress(peer)) < 0)
            return { why: peer + " is not on QOREJS_TRUSTED_PROXY" };
        var sent = String(got[header.toLowerCase()] || "").trim(), name;
        // "(null)" is what Apache makes of a variable that is not set.
        if (!sent || sent === "(null)") return { why: "no " + header + " from the web server" };
        // The bytes of the header, one character each. They have to be UTF-8.
        try { name = decodeURIComponent(escape(sent)); } catch (e) { return { why: header + " is not UTF-8" }; }
        if (name.indexOf(",") >= 0) return { why: header + " came twice, or the name has a comma" };
        if (/[\u0000-\u001f\u007f-\u009f]/.test(name)) return { why: header + " has control characters" };
        return { who: { principal: name } };
    }
    return {
        enabled: true, byProxy: true, header: header,
        setListener: function () {},
        whoIs: function (peer, got) { return look(peer, got).who || null; },
        refusal: function (peer, got) { return look(peer, got).why || ""; }
    };
}

// Browser login routes (plans/020-wui.md §9.9a), shared by --serve-state and
// --serve-web. All three answer JSON; explicit routes beat a /_qore/ static
// mount.
//   POST /_qore/login    {"token": "..."} (or token=... form-encoded)
//                        -> 200 {principal, role} + Set-Cookie | 401
//   POST /_qore/logout   -> 200 + an expired Set-Cookie
//   GET  /_qore/session  -> 200 {auth:"none"} on a host with no credentials,
//                           200 {auth:"session", principal, role} with a
//                           valid cookie, else 401 {auth:"required"}
// With proxyLogins() the first two are 404, and the third is {auth:"proxy", principal},
// or 401 {auth:"proxy"}.
// A browser client calls /session after a connect that failed before any frame
// arrived: a 401 tells "you need to log in" apart from "the server is down",
// which a browser's WebSocket API cannot (both are a bare 1006).
function installWebLogin(server, sessions, log) {
    function json(status, obj, headers) {
        return { status: status, type: "application/json",
                 headers: headers || {}, body: JSON.stringify(obj) };
    }
    function originRefused(req) {
        // Login and logout act on the session, so they get the upgrade's Origin
        // rule; a request without an Origin (curl, a script) is accepted, since
        // only a browser carries an ambient cookie a foreign page could abuse.
        var got = lowerHeaders(req.headers);
        return !!got["origin"] && !browserOriginOk(got);
    }
    function tokenFrom(req) {
        var text = String(req.body || "");
        try { var j = JSON.parse(text); if (j && typeof j.token === "string") return j.token; }
        catch (e) {}
        var m = /(?:^|&)token=([^&]*)/.exec(text);
        if (!m) return "";
        try { return decodeURIComponent(m[1].replace(/\+/g, " ")); } catch (e) { return ""; }
    }
    var BY_PROXY = "the web server in front does the login";
    server.post("/_qore/login", function (req) {
        if (originRefused(req)) return json(403, { error: "origin not allowed" });
        if (!sessions.enabled) return json(404, { error: "no credentials configured" });
        if (sessions.byProxy) return json(404, { error: BY_PROXY });
        var ok = sessions.login(tokenFrom(req));
        if (!ok) {
            log("✋ login refused from", (req.headers && (req.headers["Origin"] || req.headers["origin"])) || "(no origin)");
            // A failed guess costs the guesser a beat. Serial guessing only —
            // this is not rate limiting (plans/021-remote-authz.md §7, deferred).
            return new Promise(function (resolve) {
                setTimeout(function () { resolve(json(401, { error: "unauthorized" })); }, 300);
            });
        }
        log("● login", ok.entry.principal, "(role " + ok.entry.role + ")");
        return json(200, { principal: ok.entry.principal, role: ok.entry.role },
                    { "Set-Cookie": ok.setCookie, "Cache-Control": "no-store" });
    });
    server.post("/_qore/logout", function (req) {
        if (originRefused(req)) return json(403, { error: "origin not allowed" });
        if (sessions.byProxy) return json(404, { error: BY_PROXY });
        return json(200, { ok: true },
                    { "Set-Cookie": sessions.clearCookie(), "Cache-Control": "no-store" });
    });
    server.get("/_qore/session", function (req) {
        if (!sessions.enabled) return json(200, { auth: "none" });
        var e = sessions.whoIs(req.remoteAddress, lowerHeaders(req.headers));
        if (sessions.byProxy)
            return json(e ? 200 : 401, e ? { auth: "proxy", principal: e.principal } : { auth: "proxy" },
                        { "Cache-Control": "no-store" });
        if (!e) return json(401, { auth: "required" }, { "Cache-Control": "no-store" });
        return json(200, { auth: "session", principal: e.principal, role: e.role },
                    { "Cache-Control": "no-store" });
    });
}

// ------------------------------------------------------------------ identity --

// Per-peer authorization is layered ON TOP of the upgrade gate (installAuth):
// admission answers "may this peer open a socket"; identity answers "who is it
// and what may it touch". The credential traverses the application channel as a
// `hello` frame (plans/021-remote-authz.md §2), not the upgrade verdict — correlating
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
//
// A knob that is set but yields no principal at all (a bare token without
// "principal:", an ACL without usable entries) is an error, not an empty table:
// the operator asked for a login, and a host that derives "is a login needed"
// from the number of credentials (webSessions) would otherwise serve everyone.
function loadPrincipals(warn) {
    var byToken = Object.create(null);
    function loaded(knob) {
        admitLegacy(true);
        var none = Object.keys(byToken).length === 0;
        return { configured: true, byToken: byToken,
                 error: none ? knob + " is set but names no usable principal" : null };
    }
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
        return loaded("QOREJS_REMOTE_ACL");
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
        return loaded("QOREJS_REMOTE_TOKENS");
    }
    return { configured: false, byToken: byToken, error: null };
}

// Most peers that may hold a socket without having identified themselves yet
// (QOREJS_MAX_PENDING): default 8, 0 = no cap, anything unusable = the default.
function maxPending() {
    var n = parseInt(Sys.getenv("QOREJS_MAX_PENDING") || "8", 10);
    return n === 0 ? Infinity : n > 0 ? n : 8;
}

// An environment variable in MiB, as bytes: 0 = -1 (no limit), anything unusable =
// the default.
function mebibytes(name, dflt) {
    var n = parseFloat(Sys.getenv(name) || dflt);
    return n === 0 ? -1 : Math.round((n > 0 ? n : dflt) * 1024 * 1024);
}

// What one peer of a serve host may make it hold in memory. Peers are strangers
// until they have said hello, so this is less than HttpServer allows by itself.
function limitServer(server) {
    server.setMaximumBodySize(64 * 1024);           // a login form, the largest there is
    server.setMaxAllowedIncomingMessageSize(mebibytes("QOREJS_MAX_MESSAGE", 4));
    server.setMaximumBacklog(mebibytes("QOREJS_MAX_BACKLOG", 8));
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
    // A level the backend does not know throws; from a peer it changes nothing, and what
    // comes below must not be left out for it.
    function peer(set) { try { set(); } catch (e) {} }
    backend.clearFilters();
    if (frame["default"]) peer(() => backend.setDefaultLevel(frame["default"]));
    var f = frame.filters || {};
    for (let k in f) peer(() => backend.setFilter(k, f[k]));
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

// --------------------------------------------------------------- discovery --

// mDNS / DNS-SD (plans/027-wui-local-home.md §6): announce a bound host as
// `_qorejs._tcp` through Avahi on the system D-Bus (the dlopen'd Qore.DBus
// plugin), so a phone or a native client finds `<hostname>.local:<port>`
// without knowing the IP. TXT: `mode=` (state | web | screen) and `scheme=`
// (ws | wss | tcp — wss means the page is https).
//
//   QOREJS_MDNS        unset: announce when bound to a wildcard address (the
//                      host is meant to be reachable); never for a specific or
//                      loopback address. 0: never. 1: always (even then).
//   QOREJS_MDNS_NAME   instance name; default "<hostname> (<mode>)".
//
//
// A specific (non-loopback) bind is announced on the interface that owns the
// address only, and over that address family only: a client on another link,
// or resolving the other family, would be handed an address nothing listens
// on. Finding the interface needs the Qore.Network plugin; without it (or for
// a host name) the announcement covers every interface. Avahi does not run on
// loopback, so a loopback bind (QOREJS_MDNS=1) stays on every interface too.
//
// Best effort: no plugin, no Avahi or a refused registration costs one log
// line, never the host. Avahi renames on a name collision ("… #2") — the
// rename is logged. Entries vanish when this process exits (Avahi drops a
// client's groups with its bus connection). Avahi coming and going is
// followed (NameOwnerChanged): one that starts after the host — boot order on
// a device — or restarts gets the entry (again). A host-name change in Avahi
// (its Server state leaves "running") resets the entry and registers it again
// once running, so the SRV record names the new host.

function mdnsScope(host, log) {
    var every = { iface: -1, proto: -1, where: "" };
    var ip = String(host || "").replace(/^\[|\]$/g, "");
    if (!ip || ip === "0.0.0.0" || ip === "::" || ip === "localhost" ||
        ip === "::1" || /^127\./.test(ip))
        return every;
    var N;
    try { N = require('qore:network'); }
    catch (e) {
        log("mDNS: no Qore.Network plugin to find " + ip + "'s interface — announcing on all");
        return every;
    }
    var owner = N.QNetworkInterface.allInterfaces().filter(function (ni) {
        return ni.addresses.some(function (a) { return a.ip.split("%")[0] === ip; });
    })[0];
    if (!owner) return every;   // a host name, or an address not (yet) configured
    // Avahi protocols: 0 IPv4, 1 IPv6.
    return { iface: owner.index, proto: ip.indexOf(":") >= 0 ? 1 : 0,
             where: " on " + owner.name };
}

function announceMdns(mode, host, port, scheme, log) {
    var knob = Sys.getenv("QOREJS_MDNS");
    if (knob === "0") return false;
    var wildcard = !host || host === "0.0.0.0" || host === "::" || host === "[::]";
    if (!wildcard && knob !== "1") return false;
    var D;
    try { D = require('qore:dbus'); }
    catch (e) { log("mDNS: not announced (no Qore.DBus plugin)"); return false; }
    var AVAHI = "org.freedesktop.Avahi";
    var name = Sys.getenv("QOREJS_MDNS_NAME") || (Sys.hostname() + " (" + mode + ")");
    var txt = ["mode=" + mode, "scheme=" + scheme];
    var scope = mdnsScope(host, log);
    // The wrappers subscribed for the present Avahi instance: the group of one that
    // went away is dead, and a restarted one may hand out the same object path.
    var heard = [];
    var watching = false;   // NameOwnerChanged subscribed: a later Avahi is seen

    function forgetAvahi() {
        heard.forEach(function (o) { o.unsubscribe("StateChanged"); });
        heard = [];
    }

    function announce() {
        forgetAvahi();
        var srv = new D.QDBusInterface(AVAHI, "/", AVAHI + ".Server", "system");
        var path = srv.isValid() ? srv.call("EntryGroupNew") : undefined;
        if (!path) {
            log("mDNS: not announced (no Avahi on the system bus" +
                (srv.lastError() ? ": " + srv.lastError() : "") + ")" +
                (watching ? " — will announce when it starts" : ""));
            return false;
        }
        var group = new D.QDBusInterface(AVAHI, String(path[0]), AVAHI + ".EntryGroup", "system");
        var renames = 0;
        var added = false;      // the entry is in the group (Reset clears it)
        // A taken name: ask Avahi for the next one ("… #2") and register again.
        // Two ways to learn it: AddService fails at once for a name this host
        // already announces; StateChanged says 3 for one another host has.
        function rename() {
            var alt = ++renames <= 10 ? srv.call("GetAlternativeServiceName", [name], "s") : undefined;
            if (!alt) {
                log("mDNS: name collision on \"" + name + "\", not announced");
                return false;
            }
            log("mDNS: \"" + name + "\" is taken, trying \"" + alt[0] + "\"");
            name = alt[0];
            group.call("Reset");
            added = false;
            return register();
        }
        function register() {
            // interface/protocol -1 = every interface, IPv4 + IPv6 (or the
            // bound address's, see mdnsScope); empty domain and host =
            // Avahi's defaults (.local, this host's own name).
            if (!group.call("AddService", [scope.iface, scope.proto, 0, name, "_qorejs._tcp",
                                           "", "", port, txt], "iiussssqaay")) {
                if (/collision/i.test(group.lastError())) return rename();
                log("mDNS: registration refused: " + group.lastError());
                return false;
            }
            added = true;
            if (!group.call("Commit")) {
                log("mDNS: registration refused: " + group.lastError());
                return false;
            }
            return true;
        }
        // EntryGroup states: 0 uncommitted, 1 registering, 2 established,
        // 3 collision, 4 failure.
        group.subscribe("StateChanged", function (args) {
            var state = args[0];
            if (state === 2) {
                log("mDNS: announced \"" + name + "\" as _qorejs._tcp" + scope.where +
                    " on port " + port);
            } else if (state === 3) {
                rename();
            } else if (state === 4) {
                log("mDNS: announcement failed: " + (args[1] || "unknown error"));
            }
        });
        // Server states: 1 registering, 2 running, 3 collision (of the host
        // name), 4 failure. Leaving "running" withdraws the host's records;
        // an entry registered before would keep naming the old host.
        srv.subscribe("StateChanged", function (args) {
            var state = args[0];
            if (state === 2) {
                forgetAvahiHostName();
                if (!added) {
                    log("mDNS: Avahi is running, announcing");
                    register();
                }
            } else if (added) {
                group.call("Reset");
                added = false;
            }
        });
        heard = [srv, group];
        // Avahi still establishing its host name: wait for "running".
        var st = srv.call("GetState");
        if (st && st[0] !== 2) return true;
        return register();
    }

    var bus = new D.QDBusInterface("org.freedesktop.DBus", "/org/freedesktop/DBus",
                                   "org.freedesktop.DBus", "system");
    if (bus.isValid()) {
        bus.subscribe("NameOwnerChanged", function (args) {
            if (args[0] !== AVAHI) return;
            if (args[2]) {
                forgetAvahiHostName();
                log("mDNS: Avahi " + (args[1] ? "restarted" : "started") + ", announcing");
                announce();
            } else {
                forgetAvahi();
                log("mDNS: Avahi stopped — will announce again when it starts");
            }
        });
        watching = true;
    }
    return announce();
}

// The address of a browser host's page as a QR code on the console: a phone
// has no way to find a device on the LAN by itself (`--discover` and
// `mdns:` are qorejs-client only), and typing
// `https://cm4-2.local:4242/` on it is the worst part of a first visit. The
// host prints the code when it starts; the camera does the typing.
//
//   QOREJS_QR   0: never. "inverse": the light modules drawn, for a dark
//               background (the default assumes dark ink on light).
//
// One code per address a phone could use (pageAddresses). Best effort: a
// URL too long to encode costs one line with the plain address, never the
// host.
//
// [{ where, url }]: one entry per address a phone could reach. A specific
// bind is the one address; a wildcard bind is every up, running, non-loopback
// interface with an IPv4 address (link-local 169.254/16 only when an
// interface has nothing better) — a device on both Ethernet and Wi-Fi is
// reached by a phone on either. No Qore.Network, or no address yet (boot
// order): the device's own mDNS name.
function pageAddresses(host, port, scheme) {
    function url(name) {
        return (scheme === "wss" ? "https" : "http") + "://" +
               (name.indexOf(":") >= 0 ? "[" + name + "]" : name) + ":" + port + "/";
    }
    var name = String(host || "").replace(/^\[|\]$/g, "");
    if (name && name !== "0.0.0.0" && name !== "::")
        return [{ where: "", url: url(name) }];
    var out = [];
    try {
        var N = require('qore:network');
        N.QNetworkInterface.allInterfaces().forEach(function (ni) {
            var f = ni.flags || {};
            if (f.isLoopBack || f.isUp === false || f.isRunning === false) return;
            var v4 = ni.addresses.map(function (a) { return a.ip; }).filter(function (ip) {
                return /^\d{1,3}(\.\d{1,3}){3}$/.test(ip) && !/^127\./.test(ip) && ip !== "0.0.0.0";
            });
            var ip = v4.filter(function (a) { return a.indexOf("169.254.") !== 0; })[0] || v4[0];
            if (ip) out.push({ where: ni.name, url: url(ip) });
        });
    } catch (e) { /* no plugin */ }
    if (!out.length && ownMdnsName()) out.push({ where: "", url: url(ownMdnsName()) });
    return out;
}

function printPageQr(host, port, scheme, log) {
    var knob = Sys.getenv("QOREJS_QR");
    if (knob === "0") return false;
    var pub = publicUrl();
    var pages = pub ? [{ where: "", url: pub.url }] : pageAddresses(host, port, scheme);
    if (!pages.length) return false;
    var qr = null;
    try { qr = require(':/qorejs/qr.js'); } catch (e) { /* plain addresses below */ }
    pages.forEach(function (p) {
        var head = "page" + (p.where ? " on " + p.where : "");
        try {
            log(head + " — scan with the phone's camera:\n" + p.url + "\n" +
                qr.render(qr.encode(p.url), { inverse: knob === "inverse" }));
        } catch (e) {
            log(head + ": " + p.url);
        }
    });
    return true;
}

// The client side: find announced hosts. Both need the Qore.DBus plugin and
// Avahi; failures throw an Error whose message is the whole story.
function avahiServer() {
    var D;
    try { D = require('qore:dbus'); }
    catch (e) { throw new Error("mDNS needs the Qore.DBus plugin"); }
    var srv = new D.QDBusInterface("org.freedesktop.Avahi", "/",
                                   "org.freedesktop.Avahi.Server", "system");
    if (!srv.isValid())
        throw new Error("mDNS needs avahi-daemon on the system bus" +
                        (srv.lastError() ? " (" + srv.lastError() + ")" : ""));
    return { D: D, srv: srv };
}

// TXT records arrive as byte arrays (ArrayBuffer or number arrays) -> {k: v}.
function txtRecords(list) {
    var out = {};
    (list || []).forEach(function (rec) {
        var s = typeof rec === "string" ? rec
              : rec instanceof ArrayBuffer ? rec.toString()       // V4: UTF-8
              : String.fromCharCode.apply(null, rec);
        var eq = s.indexOf("=");
        if (eq > 0) out[s.slice(0, eq)] = s.slice(eq + 1);
    });
    return out;
}

// Everything here is the announcer's word, and any machine on the link can
// announce any name. The scheme lands in the URL, so only a known one passes;
// what a client may do with it is announcedLinkError's business.
function resolvedHost(r) {
    var txt = txtRecords(r[9]);
    var h = { name: r[2], host: r[5], address: r[7], port: r[8],
              mode: txt.mode || "", scheme: /^(ws|wss|tcp)$/.test(txt.scheme) ? txt.scheme : "ws" };
    h.url = h.scheme + "://" + (h.address.indexOf(":") >= 0 ? "[" + h.address + "]" : h.address) +
            ":" + h.port;
    return h;
}

// May a client connect to an announced host the way it announced itself?
// Returns the reason why not, or "". A client with a TLS knob set expects wss
// (the rule for an address without a scheme, remote-state-host.js), and an
// announcement must not talk it out of that: whoever answers first with
// `scheme=ws` would get its tokens in clear text.
function announcedLinkError(h) {
    var o = clientOptions();
    if (h.scheme === "wss" || !(o.caFile || o.insecure)) return "";
    return "\"" + h.name + "\" announces " + h.scheme + ", but " +
           (o.caFile ? "QOREJS_TLS_CA" : "QOREJS_TLS_INSECURE") + " is set, which requires wss" +
           " — not connecting (to connect without TLS anyway, give the address: " + h.url + ")";
}

// Resolve one announced host: done(err, {name, host, address, port, mode,
// scheme, url}). `name` is the instance name; a bare host name ("cm4") also
// finds the default "<hostname> (<mode>)" instance for `mode` ("" = any
// mode). Each candidate is resolved over IPv4 (protocol 0) and over either
// family at once — a name Avahi cannot resolve costs its 5 s timeout, so
// asking one after the other would add those up. The best-ranked answer wins
// (candidate order, then IPv4) as soon as every better-ranked ask has failed.
function resolveMdns(name, mode, done) {
    var a;
    try { a = avahiServer(); } catch (e) { return done(e.message); }
    var cands = (mode && name.indexOf("(") < 0) ? [name + " (" + mode + ")", name] : [name];
    var asks = [];
    cands.forEach(function (c) { asks.push({ name: c, proto: 0 }, { name: c, proto: -1 }); });
    var finished = false, lastErr = "";
    function settle() {
        if (finished) return;
        for (var i = 0; i < asks.length; i++) {
            if (!asks[i].done) return;                 // a better answer may still come
            if (!asks[i].host) continue;
            finished = true;
            var h = asks[i].host;
            if (mode && h.mode && h.mode !== mode)
                return done("\"" + h.name + "\" is a " + h.mode + " host, not a " + mode + " host");
            return done(null, h);
        }
        finished = true;
        done("no qorejs host announced as \"" + name + "\" (" + (lastErr || "not found") +
             ") — list them with qorejs --discover");
    }
    asks.forEach(function (ask) {
        a.srv.callAsync("ResolveService",
                        [-1, ask.proto, ask.name, "_qorejs._tcp", "local", ask.proto, 0],
                        function (reply, err) {
                            ask.done = true;
                            if (err) lastErr = String(err);
                            else ask.host = resolvedHost(reply);
                            settle();
                        }, "iisssiu");
    });
}

// Browse `_qorejs._tcp` for `ms` milliseconds, then resolve what was seen:
// done(err, [{name, host, address, port, mode, scheme, url}], sorted by name).
// ServiceBrowserPrepare + Start (Avahi >= 0.8, on the Server2 interface)
// subscribes before the first ItemNew; ServiceBrowserNew would race its
// cached items past the subscribe.
function browseMdns(ms, done) {
    var a;
    try { a = avahiServer(); } catch (e) { return done(e.message); }
    var srv2 = new a.D.QDBusInterface("org.freedesktop.Avahi", "/",
                                      "org.freedesktop.Avahi.Server2", "system");
    var path = srv2.call("ServiceBrowserPrepare", [-1, -1, "_qorejs._tcp", "local", 0], "iissu");
    if (!path)
        return done("Avahi refused to browse (" + (srv2.lastError() || "no Server2 interface") +
                    "; ServiceBrowserPrepare needs Avahi 0.8)");
    var browser = new a.D.QDBusInterface("org.freedesktop.Avahi", String(path[0]),
                                         "org.freedesktop.Avahi.ServiceBrowser", "system");
    var names = {}, failed = "";
    browser.subscribe("ItemNew", function (args) { names[args[2]] = true; });
    browser.subscribe("Failure", function (args) { failed = String(args[0]); });
    browser.call("Start");
    setTimeout(function () {
        browser.call("Free");
        browser.unsubscribe("ItemNew");
        browser.unsubscribe("Failure");
        if (failed) return done("browsing failed: " + failed);
        var keys = Object.keys(names).sort(), list = [], left = keys.length;
        if (!left) return done(null, list);
        keys.forEach(function (n, i) {
            resolveMdns(n, "", function (err, h) {
                if (!err) list[i] = h;                         // gone meanwhile: skipped
                if (--left === 0)
                    done(null, list.filter(function (x) { return !!x; }));
            });
        });
    }, ms);
}

module.exports = {
    announceMdns: announceMdns,
    printPageQr: printPageQr,
    resolveMdns: resolveMdns,
    announcedLinkError: announcedLinkError,
    browseMdns: browseMdns,
    parseBind: parseBind,
    urlHost: urlHost,
    docUrl: docUrl,
    listenOn: listenOn,
    publicUrl: publicUrl,
    proxyError: proxyError,
    clientAddress: clientAddress,
    socketAddress: socketAddress,
    servedSecurely: servedSecurely,
    pageUrl: pageUrl,
    isLoopback: isLoopback,
    warnAboutProxy: warnAboutProxy,
    clientOptions: clientOptions,
    installAuth: installAuth,
    webSessions: webSessions,
    proxyLogins: proxyLogins,
    installWebLogin: installWebLogin,
    lowerHeaders: lowerHeaders,
    browserOriginOk: browserOriginOk,
    trustedHost: trustedHost,
    loadPrincipals: loadPrincipals,
    lookupPrincipal: lookupPrincipal,
    maxPending: maxPending,
    limitServer: limitServer,
    grantAllows: grantAllows,
    discoverOwnCategory: discoverOwnCategory,
    muteOwn: muteOwn,
    attachLogBackend: attachLogBackend,
    applyLogFilter: applyLogFilter,
    injectRemoteRecord: injectRemoteRecord
};
