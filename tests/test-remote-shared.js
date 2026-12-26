// Unit tests for the pure parts of app/qorejs/remote-shared.js: what the serve
// hosts make of their arguments and credentials. End to end:
// tests/tui/test-serve-startup.sh, test-wui-rung1.sh, test-serve-authz.sh.
var t = require("../lib/test");
var shared = require(":/qorejs/remote-shared.js");

t.run("parseBind: [host:]port", function () {
    t.deepEqual(shared.parseBind("0.0.0.0:4242"), { host: "0.0.0.0", port: 4242 }, "IPv4");
    t.deepEqual(shared.parseBind("4242"), { host: "0.0.0.0", port: 4242 }, "port alone");
    t.deepEqual(shared.parseBind(":4242"), { host: "", port: 4242 }, "empty host = every address");
    t.deepEqual(shared.parseBind("[::1]:0"), { host: "::1", port: 0 }, "IPv6 in brackets");
    t.deepEqual(shared.parseBind("::1:4242"), { host: "::1", port: 4242 }, "IPv6 without them");
    t.deepEqual(shared.parseBind("[::]:80"), { host: "::", port: 80 }, "IPv6 wildcard");
    // parseInt would take the leading 192 of an address for the port.
    ["", "host", "192.168.1.5", "[::1]", "1.2.3.4:99999", "h:12x", "h:-1", "h:"].forEach(function (s) {
        t.equal(shared.parseBind(s), null, "refused: " + JSON.stringify(s));
    });
    t.equal(shared.urlHost("::1"), "[::1]", "brackets in a URL");
    t.equal(shared.urlHost("10.0.0.1"), "10.0.0.1", "none for IPv4");
});

t.run("docUrl: a path is not a URL", function () {
    t.equal(shared.docUrl("/a/b.qml"), "file:///a/b.qml", "plain");
    t.equal(shared.docUrl("/a%20b/c#d/e?f.qml"), "file:///a%2520b/c%23d/e%3Ff.qml", "%, # and ? escaped");
    t.equal(shared.docUrl("qrc:/x.qml"), "qrc:/x.qml", "qrc URL as is");
    t.equal(shared.docUrl(":/x.qml"), "qrc:/x.qml", "resource path");
    t.match(shared.docUrl("rel.qml"), /^file:\/\/\/.*\/rel\.qml$/, "relative to the CWD");
});

t.run("maxPending: 0 is no cap, garbage is the default", function () {
    [["", 8], ["3", 3], ["0", Infinity], ["-1", 8], ["many", 8]].forEach(function (c) {
        Sys.setenv("QOREJS_MAX_PENDING", c[0]);
        t.equal(shared.maxPending(), c[1], JSON.stringify(c[0]));
    });
    Sys.unsetenv("QOREJS_MAX_PENDING");
});

t.run("listenOn: half a TLS configuration is refused, not served in clear", function () {
    var calls = [];
    var server = { listen: function () { calls.push("ws"); return 1; },
                   listenTls: function () { calls.push("wss"); return 2; } };
    Sys.setenv("QOREJS_TLS_CERT", "/c.pem");
    var r = shared.listenOn(server, "h", 0);
    t.equal(r.port, 0, "cert alone: not listening");
    t.match(r.error, /QOREJS_TLS_KEY is not/, "says what is missing");
    Sys.unsetenv("QOREJS_TLS_CERT");
    Sys.setenv("QOREJS_TLS_KEY", "/k.pem");
    t.match(shared.listenOn(server, "h", 0).error, /QOREJS_TLS_CERT is not/, "key alone");
    t.equal(calls.length, 0, "nothing was bound");
    Sys.setenv("QOREJS_TLS_CERT", "/c.pem");
    t.equal(shared.listenOn(server, "h", 0).scheme, "wss", "both: TLS");
    Sys.unsetenv("QOREJS_TLS_CERT");
    Sys.unsetenv("QOREJS_TLS_KEY");
    t.equal(shared.listenOn(server, "h", 0).scheme, "ws", "neither: plain");
});

t.run("webSessions: every token of a principal logs in", function () {
    function entry(p) { return { principal: p, role: p, logGrant: [], src: false, doc: null }; }
    function sessionsFor(tokens) {
        var byToken = Object.create(null);
        for (var k in tokens) byToken[k] = entry(tokens[k]);
        return shared.webSessions({ configured: true, byToken: byToken });
    }
    function cookie(r) { return r.setCookie.split(";")[0]; }
    Sys.setenv("QOREJS_WEB_SECRET", "k");
    var s = sessionsFor({ one: "ops", two: "ops", adm: "admin" });
    ["one", "two", "adm"].forEach(function (tok) {
        var r = s.login(tok);
        t.ok(!!r, tok + " logs in");
        var who = r && s.verify(cookie(r));
        t.equal(who && who.principal, tok === "adm" ? "admin" : "ops", tok + "'s cookie is accepted");
    });
    t.equal(s.login("three"), null, "an unknown token does not");
    // The cookie belongs to the token, not only to the principal: dropping one
    // token ends its sessions and leaves the other's alone.
    var one = cookie(s.login("one")), two = cookie(s.login("two"));
    var later = sessionsFor({ two: "ops", adm: "admin" });
    t.equal(later.verify(one), null, "a dropped token's cookie is dead");
    t.equal(later.verify(two).principal, "ops", "the kept one's is not");
    Sys.unsetenv("QOREJS_WEB_SECRET");
});

// A level that is not known throws in the backend. From a peer it must not end the
// function before its limits are set again: clearFilters() has taken them away.
var got = [], backend = Log.callbackBackend(function (r) { got.push(r.category); });
backend.setDefaultLevel("off");
Log.addBackend(backend);
shared.applyLogFilter(backend, { default: "loud", filters: { "ops.net": 5, secret: "dbg", "ops.x": "wrn" } },
                      "own", ["ops.*"]);
Log.muteChain(true);
["secret", "own", "other"].forEach(c => Log.get(c).err("x"));
Log.get("ops.x").inf("x");
Log.get("ops.x").err("x");
Log.muteChain(false);
setTimeout(function () {
    t.run("applyLogFilter: a wrong level from a peer", function () {
        t.deepEqual(got, ["ops.x"], "only what the grant and the filter allow");
    });
    t.summary();
}, 50);
