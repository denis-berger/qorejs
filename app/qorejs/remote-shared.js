// What the remote hosts have in common: TLS, the upgrade gate, browser logins, principals, the
// log channel, mDNS. Required as `:/qorejs/remote-shared.js`.

// ---------------------------------------------------------------- transport --

// "[host:]port" -> {host, port}, or null. `host` comes without the brackets of an IPv6 address,
// as listen() wants it; urlHost() puts them back.
function parseBind(bind) {
    var m = /^(?:(.*):)?(\d+)$/.exec(bind);
    if (!m || Number(m[2]) > 65535) return null;         // port 0 = ephemeral
    var bare = m[1] === undefined;
    return { host: bare ? "0.0.0.0" : m[1].replace(/^\[(.*)\]$/, "$1"), port: Number(m[2]) };
}
function urlHost(host) {
    return host.indexOf(":") >= 0 ? "[" + host + "]" : host;
}

// The URL of a document: a path, against the working directory, or a resource (qrc:/, :/).
// `%`, `#` and `?` mean something in a URL.
function docUrl(name) {
    if (name.indexOf("qrc:") === 0) return name;
    if (name.indexOf(":/") === 0) return "qrc" + name;
    var abs = (name.charAt(0) === "/") ? name : new QDir(name).absolutePath();
    return "file://" + abs.replace(/[%#?]/g, encodeURIComponent);
}

// {port, scheme, error}; port 0: not listening. With TLS when QOREJS_TLS_CERT and _KEY are set.
// Only one of them is an error: who asked for TLS must not get plain ws.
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

// The address browsers use when Apache or nginx is in front (docs/wui/deploy.md): null when it is
// not set, { error }, or { url, origin, https }.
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

// Not even loopback is trusted by itself: any local process could send the header.
function trustedProxies() {
    return Sys.getenv("QOREJS_TRUSTED_PROXY").split(",").map(plainAddress)
              .filter(function (s) { return s.length > 0; });
}

function proxyUserHeader() {
    return Sys.getenv("QOREJS_PROXY_USER_HEADER").trim();
}

// What is wrong with these settings, or "". A proxy given by name, say, would never match.
// `takesUser`: this host knows QOREJS_PROXY_USER_HEADER. One that does not must refuse it, since
// whoever set it believes that there is a login.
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

// Who sent a request that arrived from `peer` with these (lowercased) headers? Every proxy
// appends the address it was called from: the list is read from its end, as long as the one who
// wrote the entry is trusted. The rest is the client's own claim.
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

// For WebSocket.open(url, options).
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

// Takes as long for a wrong guess as for a nearly right one, as far as V4 lets it. The length
// still shows.
function constantTimeEqual(a, b) {
    if (a.length !== b.length) return false;
    var diff = 0;
    for (var i = 0; i < a.length; i++)
        diff |= (a.charCodeAt(i) ^ b.charCodeAt(i));
    return diff === 0;
}

// Is `origin` this server's own page, at an address that DNS rebinding cannot forge? A rebound
// evil.example has the same Origin and Host too, but can never be an IP literal, `localhost` or
// our own `.local` name. Any other name has to be on QOREJS_ALLOW_ORIGIN.
function sameOriginLiteral(origin, hostHeader) {
    var m = /^[a-z][a-z0-9+.-]*:\/\/([^/]+)$/i.exec(origin);
    if (!m || !hostHeader) return false;
    var authority = m[1].toLowerCase();
    if (authority !== String(hostHeader).toLowerCase()) return false;
    return literalAuthority(authority);
}

// `authority`: host[:port].
function literalAuthority(authority) {
    var hostname = authority.charAt(0) === "["
        ? authority.slice(1, authority.indexOf("]"))            // [v6]:port
        : authority.replace(/:\d+$/, "");
    return hostname === "localhost"
        || /^\d{1,3}(\.\d{1,3}){3}$/.test(hostname)
        || hostname.indexOf(":") >= 0                           // an IPv6 literal
        || ownMdnsNames().indexOf(hostname) >= 0;
}

// `<hostname>.local`. Only multicast on the link resolves it (RFC 6762), never public DNS: who can
// forge it is on the LAN already and reaches the device directly.
function ownMdnsName() {
    var h = String(Sys.hostname() || "").toLowerCase().split(".")[0];
    return h ? h + ".local" : "";
}

// The name Avahi really answers for: if another device has ours, it takes `cm4-2.local` and does
// not tell the kernel. Asked ahead of time, never while a request waits: avahi-daemon may hang.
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
        // Only `<label>.local` can be trusted, see ownMdnsName(). The dot at the end is Avahi's.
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

// Avahi was started again or has a new name.
function forgetAvahiHostName() {
    avahiName.at = -1;
}

// May a page request, which has no Origin, be answered with the content of the document? Not
// under a name that may be rebound (see sameOriginLiteral), whose page could read it. That gets
// the empty shell, and the content comes over the WebSocket, whose Origin is checked
// (plans/020-wui.md §9.13b).
function trustedHost(got) {
    var host = String(got["host"] || "").toLowerCase();
    if (!host) return false;
    if (literalAuthority(host)) return true;
    return allowedOrigins().some(function (o) {
        var m = /^[a-z][a-z0-9+.-]*:\/\/([^/]+)$/i.exec(o);
        return !!m && m[1].toLowerCase() === host;
    });
}

// QOREJS_ALLOW_ORIGIN and the origin of QOREJS_PUBLIC_URL.
function allowedOrigins() {
    var list = (Sys.getenv("QOREJS_ALLOW_ORIGIN") || "").split(",")
                 .map(function (s) { return s.trim(); })
                 .filter(function (s) { return s.length > 0; });
    var pub = publicUrl();
    if (pub && pub.origin && list.indexOf(pub.origin) < 0) list.push(pub.origin);
    return list;
}

function lowerHeaders(h) {
    var got = {};
    for (var k in (h || {})) got[String(k).toLowerCase()] = h[k];
    return got;
}

// May a browser with these (lowercased) headers act on this device? For everything a cookie
// authenticates: the upgrade, login, logout.
function browserOriginOk(got) {
    var origin = got["origin"] || "";
    if (!origin) return false;
    return sameOriginLiteral(origin, got["host"]) || allowedOrigins().indexOf(origin) >= 0;
}

// The gate in front of every WebSocket. Returns whether a token or a list of origins is set; the
// hosts warn if not.
//
// - A browser on a foreign page is refused even without any setting: a page the operator happens
//   to visit could drive a device on the LAN. Peers without an Origin (qorejs clients) pass.
// - QOREJS_REMOTE_TOKEN: `Authorization: Bearer`, which a browser cannot send with a WebSocket.
// - QOREJS_ALLOW_ORIGIN: an Origin that is not listed is refused. So is none at all, unless there
//   is a token too: leaving it out would be the way around the list.
// - `sessions` (webSessions, proxyLogins): a login instead of the token, only from an acceptable
//   Origin, since a browser sends the cookie whoever's page asks. Without a login it gets 401, and
//   learns from /_qore/session that this is the reason.
// - `helloIdentifies`, only for a protocol with `hello`: a browser from a listed foreign Origin
//   passes without a session. Unlike a cookie, a hello is never sent on a page's behalf. The
//   device's own page has to log in.
function installAuth(server, warn, sessions, helloIdentifies) {
    var token   = Sys.getenv("QOREJS_REMOTE_TOKEN");
    var origins = allowedOrigins();
    ownMdnsNames();   // ask Avahi for the host name now, not at the first request

    server.setWebSocketAuth(function (req) {
        var got = lowerHeaders(req.headers);

        var origin = got["origin"] || "";
        // As with a cookie, the browser sends this login whoever's page asks.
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
        var ownPage = origin && sameOriginLiteral(origin, got["host"]);
        if (origin && !ownPage && !token && origins.length === 0) {
            if (warn) warn("refused upgrade: foreign origin " + origin +
                           " (add it to QOREJS_ALLOW_ORIGIN to allow it)");
            return { status: 403, reason: "origin not allowed" };
        }
        // No list: the setting is not in use, and the token decides.
        if (origin && origins.length > 0) {
            if (!ownPage && origins.indexOf(origin) < 0) {
                if (warn) warn("refused upgrade: origin " + origin);
                return { status: 403, reason: "origin not allowed" };
            }
        } else if (origins.length > 0 && !token) {
            if (warn) warn("refused upgrade: no origin header");
            return { status: 403, reason: "origin required" };
        }
        // A host with only a token lets foreign pages and peers without an Origin come this far.
        // Their cookie does not count.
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
            // A qorejs peer, which has no Origin, says `hello` behind this gate.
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

// Browser sessions (docs/tui/15-device-state.md, "Browser login"): a token is traded for an
// HttpOnly cookie, which scripts of the page cannot read.
//
//   v1.<principal, URI-encoded>.<expiry, epoch s>.<mac>
//   mac = HMAC-SHA256(key, "v1\n" + principal + "\n" + expiry + "\n" + token)
//
// The token is in the MAC, so a new one ends the sessions of the old one. The name of the cookie
// has the port in it: cookies belong to a host whatever the port, and two devices behind one
// address would overwrite each other's. It is checked when a socket opens; an open one outlives
// expiry and logout.
function webSessions(principalSet) {
    // principal -> [{ entry, token }]: one may have several tokens. No prototype: the name comes
    // from a cookie, see loadPrincipals().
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
        // Without credentials the device is open, there is nothing to log in to.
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
            // From the right: the principal may have dots.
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

        // The entry of who sent a request from `peer` with these (lowercased) headers, or null.
        whoIs: function (peer, got) { return this.verify(got["cookie"]); },

        clearCookie: function () { return name() + "=" + attrs(0); }
    };
}

// In place of webSessions() when the web server in front does the login and says who it is in the
// header QOREJS_PROXY_USER_HEADER (docs/wui/deploy.md). null when that is not set.
//
// The header counts only from a peer on QOREJS_TRUSTED_PROXY. The web server has to replace it: if
// it adds to what the visitor sent, the two arrive as a list. So a name with a comma is refused.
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

// /_qore/login, /_qore/logout and /_qore/session (docs/tui/15-device-state.md, "Browser login").
// With proxyLogins() the first two are 404, the third is {auth:"proxy", principal} or 401.
function installWebLogin(server, sessions, log) {
    function json(status, obj, headers) {
        return { status: status, type: "application/json",
                 headers: headers || {}, body: JSON.stringify(obj) };
    }
    function originRefused(req) {
        // Without an Origin it is not a browser, whose cookie a foreign page could use.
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
            // Slows down guessing one after the other, no more (plans/021-remote-authz.md §7).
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

// QOREJS_REMOTE_TOKENS or _ACL (docs/tui/15-device-state.md) -> { configured, byToken, error }. The
// name of a principal is its role. With QOREJS_REMOTE_TOKEN alone `configured` is false: no hello,
// everything allowed. Beside one of the two its holder is the principal "@", who may do everything;
// otherwise the peer would pass the upgrade gate and fail at the hello.
//
// `byToken` has no prototype and is asked through lookupPrincipal() only: the key comes from a peer,
// and "constructor" would find a function, a principal without a role and without a limit to the
// log records it gets.
//
// A setting that names no principal is an error, not an empty table: webSessions() would take that
// for "no login needed" and serve everybody. `warn` is told of entries that are ignored.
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
                // The document --serve shows this principal; null: the one of the command line.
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

// How many peers may hold a socket without having said hello. With QOREJS_REMOTE_TOKENS alone there
// is no upgrade gate: whoever reaches the port could hold any number of them and try tokens.
// 0: no limit, unusable: the default.
function maxPending() {
    var n = parseInt(Sys.getenv("QOREJS_MAX_PENDING") || "8", 10);
    return n === 0 ? Infinity : n > 0 ? n : 8;
}

// A size in MiB, as bytes. 0: no limit (-1), unusable: the default.
function mebibytes(name, dflt) {
    var n = parseFloat(Sys.getenv(name) || dflt);
    return n === 0 ? -1 : Math.round((n > 0 ? n : dflt) * 1024 * 1024);
}

// What a peer, a stranger until its hello, can make a host hold in memory.
function limitServer(server) {
    server.setMaximumBodySize(64 * 1024);           // a login form, the largest there is
    server.setMaxAllowedIncomingMessageSize(mebibytes("QOREJS_MAX_MESSAGE", 4));
    server.setMaximumBacklog(mebibytes("QOREJS_MAX_BACKLOG", 8));
}

// The entry for a peer's token, or null. The only way to ask, see loadPrincipals().
function lookupPrincipal(byToken, token) {
    if (typeof token !== "string" || !token.length) return null;
    if (!Object.prototype.hasOwnProperty.call(byToken, token)) return null;
    var e = byToken[token];
    if (!e || typeof e.role !== "string" || typeof e.principal !== "string") return null;
    return e;
}

// ----------------------------------------------------------------------- log --

// The log category of the calling file. It comes from the name of the file that logs (quirk #35),
// so `probe` has to be a closure of the caller. Only at startup, before there is a client or a
// Worker: a record of another thread could be the last one in the ring, and would not reach the
// terminal.
function discoverOwnCategory(probe) {
    Log.muteChain(true);             // the probe must not reach the terminal
    probe();                         // one record, into the ring
    Log.muteChain(false);
    var h = Log.history();
    var tail = h[h.length - 1];
    return tail ? tail.category : "default";
}

// What a host prints must not go to a peer: it names methods, arguments and paths, and each record
// sent would make the next one.
function muteOwn(backend, ownCategory) {
    backend.setFilter(ownCategory, "off");
    backend.setFilter("default", "off");
}

// "*" is the only wildcard. The rest is escaped, "." above all: "ops.net" is not "opsXnet".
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

// Does `grant` (category globs, null: everything) cover this filter key of a peer? One that is
// broader than the grant, "ops.*" for "ops.net", is not covered.
function grantAllows(grant, key) {
    if (!grant) return true;                       // null/undefined ⇒ unrestricted
    if (grant.indexOf("*") >= 0) return true;
    for (var i = 0; i < grant.length; i++)
        if (grantGlobToRegex(grant[i]).test(key)) return true;
    return false;
}

// The backend that sends log records to a peer, for Log.removeBackend() when it goes. `grant`:
// category globs, null: everything, []: nothing.
function attachLogBackend(peer, send, ownCategory, grant) {
    var b = Log.callbackBackend(function (rec) {
        if (peer.closed || peer.sendingLog) return;
        peer.sendingLog = true;      // a failing send warns -> would re-enter
        try { send(JSON.stringify({ t: "log", rec: rec })); } catch (e) {}
        peer.sendingLog = false;
    });
    muteOwn(b, ownCategory);
    // Nothing until the peer asks for a category it was granted.
    if (grant && grant.indexOf("*") < 0) b.setDefaultLevel("off");
    Log.addBackend(b);
    return b;
}

// A peer's {t:"logfilter"}. An exact key beats a mute, so muteOwn() comes after the peer's own
// filters, and the grant last.
function applyLogFilter(backend, frame, ownCategory, grant) {
    if (!backend) return;
    // An unknown level throws. It is ignored: what comes below has to run.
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

// A record of the other process, in this one's log as `dev.<category>`.
function injectRemoteRecord(rec, prefix) {
    Log.inject({ level: rec.level, category: (prefix || "dev.") + rec.category,
                 file: rec.file, line: rec.line, time: rec.time, msg: rec.msg });
}

// --------------------------------------------------------------- discovery --

// A host announces itself as `_qorejs._tcp` through Avahi (docs/tui/14-remote.md). Without the DBus
// plugin or Avahi that costs one line of log, never the host.
//
// An address is announced on its own interface and for its own family only: elsewhere a client would
// be handed one where nothing listens. Avahi does not run on loopback.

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
    // Of the present Avahi: the group of one that is gone is dead, and the next may reuse its path.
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
        // The name is taken: by this host, then AddService fails, or by another, then StateChanged
        // says 3.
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
            // -1: every interface, both families. Empty domain and host: Avahi's defaults.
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
        // 0 uncommitted, 1 registering, 2 established, 3 collision, 4 failure.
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
        // 1 registering, 2 running, 3 collision (of the host name), 4 failure. An entry from before
        // it left "running" names the old host.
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
        // Not running yet: StateChanged goes on from here.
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

// [{ where, url }]: where a phone could reach the page. The address that is bound, else one IPv4
// address per interface that runs, 169.254/16 only if it has no other. Without Qore.Network, or
// before there is an address, the `.local` name.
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

// Throws an Error with a text for the user when the plugin or Avahi is missing.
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

// TXT records -> {k: v}. Each is bytes: an ArrayBuffer or an array of numbers.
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

// All of it is the word of a stranger: any machine on the link can announce any name.
function resolvedHost(r) {
    var txt = txtRecords(r[9]);
    var h = { name: r[2], host: r[5], address: r[7], port: r[8],
              mode: txt.mode || "", scheme: /^(ws|wss|tcp)$/.test(txt.scheme) ? txt.scheme : "ws" };
    h.url = h.scheme + "://" + (h.address.indexOf(":") >= 0 ? "[" + h.address + "]" : h.address) +
            ":" + h.port;
    return h;
}

// Why a client must not connect to a host in the way it was announced, or "". With a TLS setting
// only wss will do: whoever answers first with `scheme=ws` would get the tokens in clear text.
function announcedLinkError(h) {
    var o = clientOptions();
    if (h.scheme === "wss" || !(o.caFile || o.insecure)) return "";
    return "\"" + h.name + "\" announces " + h.scheme + ", but " +
           (o.caFile ? "QOREJS_TLS_CA" : "QOREJS_TLS_INSECURE") + " is set, which requires wss" +
           " — not connecting (to connect without TLS anyway, give the address: " + h.url + ")";
}

// done(err, {name, host, address, port, mode, scheme, url}). `name`: the instance, or only its host,
// "cm4" for "cm4 (web)". `mode`: "" for any. All are asked at once, as a miss takes Avahi 5 s. The
// first in the list that is found wins.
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

// done(err, [{name, host, address, port, mode, scheme, url}]), sorted by name, after `ms`
// milliseconds. ServiceBrowserPrepare and Start (Avahi 0.8): with ServiceBrowserNew the first items
// could come before subscribe().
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
