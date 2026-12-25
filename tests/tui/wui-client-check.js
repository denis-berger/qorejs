// requires: httpserver
// The browser client library (lib/web/device-client.js) driven INSIDE qorejs —
// plans/020-wui.md §11.4 tier 1. The library is written against the browser
// WebSocket API; a small shim maps that onto qore:httpserver's WebSocket, so the
// same file a browser loads from /_qore/ runs here against the real
// --serve-state host. Driven by test-wui-rung0.sh, which owns the server.
//
//   qorejs wui-client-check.js live <host:port>    full lifecycle: API checks,
//          then waits for the runner to restart the device (same interface ⇒
//          RESUMED), then restart it changed (⇒ CHANGED, client stops).
//   qorejs wui-client-check.js origin <host:port> <origin> [cookie]
//          one connect with that Origin (and Cookie) header; prints ORIGIN
//          ACCEPTED or ORIGIN REFUSED.
//   qorejs wui-client-check.js anon <host:port>
//          an authz host never hears a hello from a browser client; the client
//          must land on "unauthorized" and STOP retrying.
//   qorejs wui-client-check.js login <host:port> <token> <cookie>
//          a browser on a credentialed host: refused upgrade -> session probe ->
//          "unauthorized"; wrong token rejected; login -> connected AS the
//          principal; logout -> "unauthorized" again. <cookie> is a session the
//          runner minted with curl — it stands in for the browser's cookie jar,
//          which qorejs's XHR keeps but its WebSocket does not read.
//   qorejs wui-client-check.js hello <host:port> <origin> <token> [path]
//          a browser-like peer that HAS a token (the wasm client,
//          plans/027-wui-local-home.md §6): Origin header, no cookie, identifies by
//          `hello`. Prints HELLO ACCEPTED (iface arrived), HELLO UNAUTHORIZED
//          (the device turned the token down) or HELLO REFUSED (upgrade refused).
//          [path] defaults to /device (the state seam's socket).
//
// exit() is deferred (quirk #7) — every failure path returns after it.
var Q = require('qore:httpserver');
var DeviceClient = require('../../lib/web/device-client.js');

var mode = argv[1], bind = argv[2], originArg = argv[3] || "", cookieArg = argv[4] || "";
var URL_ = "ws://" + bind + "/device";       // not `URL`: V4's native global wins

var failed = false;
function fail(msg) { if (failed) return; failed = true; print("FAIL " + msg); exit(1); }
function pass(msg) { print("PASS " + msg); }

// --- browser WebSocket API over qore's ---------------------------------------
var shimOrigin = "", shimCookie = "";
function BrowserWS(url) {
    var self = this;
    var ws = new Q.WebSocket();
    var done = false;
    this.readyState = 0;
    function closeOnce(code, reason) {
        if (done) return;
        done = true;
        self.readyState = 3;
        if (self.onclose) self.onclose({ code: code, reason: reason || "" });
    }
    ws.connected.connect(function () { self.readyState = 1; if (self.onopen) self.onopen({}); });
    ws.message.connect(function (t) { if (self.onmessage) self.onmessage({ data: t }); });
    ws.closed.connect(function (code, reason) { closeOnce(code, reason); });
    // A refused or failed connect emits only an error; the browser API always
    // follows onerror with onclose (code 1006), so the shim does too.
    ws.error.connect(function (e) {
        if (self.onerror) self.onerror({ message: e });
        if (self.readyState !== 1) closeOnce(1006, String(e));
    });
    this.send = function (t) { ws.send(t); };
    this.close = function (c, r) { if (!done) ws.close(c || 1000, r || ""); };
    var headers = {};
    if (shimOrigin) headers["Origin"] = shimOrigin;
    if (shimCookie) headers["Cookie"] = shimCookie;
    ws.open(url, { headers: headers });
}

var guard = setTimeout(function () { fail("timeout in mode " + mode); }, 30000);

// -----------------------------------------------------------------------------
if (mode === "live") {
    var dev = DeviceClient.connect({ url: URL_, WebSocket: BrowserWS, minDelay: 100, maxDelay: 300 });
    var readies = 0, firstHash = "", temps = [], statuses = [];
    dev.on("status", function (s) { statuses.push(s); });
    dev.watch("cpuTemperature", function (v) { temps.push(v); });

    dev.on("ready", function (iface, state) {
        readies++;
        if (readies === 1) { firstHash = dev.hash; phase1(iface, state); }
        else if (readies === 2) {
            if (dev.hash !== firstHash) return fail("resume changed the hash");
            if (dev.state.ledOn !== false) return fail("resume kept a stale ledOn: " + dev.state.ledOn);
            if (statuses.indexOf("closed") < 0) return fail("no `closed` status between connects");
            print("RESUMED OK");
        }
    });
    dev.on("interfaceChanged", function (newHash, oldHash) {
        if (oldHash !== firstHash || newHash === firstHash) return fail("interfaceChanged hashes wrong");
        // Stopped means stopped: no reconnect after a changed interface.
        setTimeout(function () {
            if (dev.status !== "changed") return fail("status after change: " + dev.status);
            if (readies !== 2) return fail("client reconnected after an interface change");
            clearTimeout(guard);
            print("CHANGED OK");
            exit(0);
        }, 700);
    });

    var phase1 = function (iface, state) {
        if (dev.name !== "SystemInfo") return fail("name " + dev.name);
        if (state.model !== "CM4") return fail("dump model " + state.model);
        if (!dev.property("model") || dev.property("model").writable) return fail("model desc");
        if (dev.property("_tick")) return fail("_tick leaked into the interface");
        pass("ready: iface + dump applied");

        var threw = false;
        try { dev.set("model", "X"); } catch (e) { threw = e instanceof TypeError; }
        if (!threw) return fail("set on a read-only property did not throw");
        pass("read-only set refused locally");

        var seen = [];
        var off = dev.on("prop", function (n, v, fromServer) { if (n === "ledOn") seen.push([v, fromServer]); });
        dev.set("ledOn", true);
        off();
        if (dev.state.ledOn !== true || seen.length !== 1 || seen[0][1] !== false)
            return fail("optimistic set: " + JSON.stringify(seen));
        pass("set is optimistic (local prop event, fromServer=false)");

        dev.call("getLed").then(function (v) {
            if (v !== true) throw new Error("getLed after set -> " + v);
            pass("the write reached the device");
            return dev.call("echo", "a", "b");
        }).then(function (v) {
            if (v !== "a:b") throw new Error("echo -> " + v);
            pass("call round-trip");
            return dev.call("boom").then(function () { throw new Error("boom resolved"); },
                                         function (e) { if (!/kaboom/.test(e.message)) throw e; });
        }).then(function () {
            pass("device throw rejects the promise");
            return dev.call("nope").then(function () { throw new Error("nope resolved"); },
                                         function (e) { if (!(e instanceof TypeError)) throw e; });
        }).then(function () {
            pass("undeclared method rejected without a round-trip");
            // The device ramps cpuTemperature every 500 ms; the watcher saw the
            // dump value at once and must see the stream after it.
            setTimeout(function () {
                if (temps.length < 2) return fail("no streamed cpuTemperature (" + temps.length + ")");
                pass("property stream (" + temps.length + " values)");
                print("PHASE1 OK");
            }, 1200);
        }).catch(function (e) { fail(String(e && e.message || e)); });
    };

} else if (mode === "origin") {
    shimOrigin = originArg;
    shimCookie = cookieArg;
    var dev2 = DeviceClient.connect({ url: URL_, WebSocket: BrowserWS, minDelay: 5000 });
    dev2.on("ready", function () { clearTimeout(guard); print("ORIGIN ACCEPTED"); dev2.close(); exit(0); });
    dev2.on("status", function (s) {
        if (s !== "closed") return;
        clearTimeout(guard); print("ORIGIN REFUSED"); dev2.close(); exit(0);
    });

} else if (mode === "hello") {
    var hw = new Q.WebSocket(), up = false, said = false;
    function say(what) { if (said) return; said = true; clearTimeout(guard); print("HELLO " + what); hw.close(1000, ""); exit(0); }
    hw.connected.connect(function () {
        up = true;
        hw.send(JSON.stringify({ t: "hello", token: cookieArg, proto: 1 }));
    });
    hw.message.connect(function (t) {
        var f;
        try { f = JSON.parse(t); } catch (e) { return; }
        if (f.t === "iface") say("ACCEPTED");
        else if (f.t === "error" && f.code === "unauthorized") say("UNAUTHORIZED");
    });
    hw.closed.connect(function () { if (!up) say("REFUSED"); });
    hw.error.connect(function () { if (!up) say("REFUSED"); });
    hw.open("ws://" + bind + (argv[5] || "/device"), { headers: { "Origin": originArg } });

} else if (mode === "anon") {
    var dev3 = DeviceClient.connect({ url: URL_, WebSocket: BrowserWS, minDelay: 100, maxDelay: 200 });
    var connects = 1;      // the first "connecting" fired inside connect() itself
    dev3.on("status", function (s) {
        if (s === "connecting") connects++;
        if (s !== "unauthorized") return;
        // Stopped: a refused identity must not become a reconnect loop.
        setTimeout(function () {
            if (connects !== 1) return fail("retried after unauthorized (" + connects + " connects)");
            if (dev3.status !== "unauthorized") return fail("status moved on: " + dev3.status);
            clearTimeout(guard);
            print("UNAUTHORIZED OK");
            exit(0);
        }, 800);
    });
    dev3.on("ready", function () { fail("an anonymous browser got the interface"); });

} else if (mode === "login") {
    // argv: login <host:port> <token> <cookie>
    var token = originArg;
    shimOrigin = "http://" + bind;          // the device's own page, by IP literal
    var dev4 = DeviceClient.connect({ url: URL_, WebSocket: BrowserWS, minDelay: 100, maxDelay: 200 });
    var tries = 1, t0 = Date.now(), phase = "refused";
    dev4.on("status", function (s) {
        if (s === "connecting") tries++;
        if (s !== "unauthorized") return;
        if (phase === "refused") {
            phase = "login";
            // The 401 at the upgrade is indistinguishable from "device down" on
            // the socket; the session probe is what stopped the retries, fast —
            // not the 5 s hello timeout.
            if (tries !== 1) return fail("retried before the probe stopped it (" + tries + ")");
            if (Date.now() - t0 > 2500) return fail("unauthorized took " + (Date.now() - t0) + " ms");
            pass("refused upgrade + session probe -> unauthorized");
            dev4.session().then(function (st) {
                if (st.auth !== "required") throw new Error("session before login: " + JSON.stringify(st));
                return dev4.login("not-the-token").then(function () { throw new Error("wrong token logged in"); },
                    function (e) { if (e.status !== 401) throw e; });
            }).then(function () {
                if (dev4.status !== "unauthorized") throw new Error("a failed login reconnected");
                pass("wrong token rejected (401), still stopped");
                shimCookie = cookieArg;             // the jar now holds a session
                return dev4.login(token);
            }).then(function (who) {
                if (!who || who.principal !== "ops") throw new Error("login -> " + JSON.stringify(who));
                pass("login -> " + who.principal);
            }).catch(function (e) { fail(String(e && e.message || e)); });
        } else if (phase === "logout") {
            dev4.session().then(function (st) {
                if (st.auth !== "required") return fail("session after logout: " + JSON.stringify(st));
                clearTimeout(guard);
                print("LOGIN OK");
                exit(0);
            });
        }
    });
    dev4.on("ready", function (iface, state) {
        if (phase !== "login") return fail("ready in phase " + phase);
        if (dev4.principal !== "ops" || dev4.role !== "ops")
            return fail("welcome: " + dev4.principal + "/" + dev4.role);
        if (typeof state.model !== "string") return fail("no dump after login");
        pass("connected as ops by cookie (no hello)");
        dev4.session().then(function (st) {
            if (st.auth !== "session" || st.principal !== "ops")
                throw new Error("session after login: " + JSON.stringify(st));
            pass("session route sees the cookie");
            phase = "logout";
            shimCookie = "";
            return dev4.logout();
        }).catch(function (e) { fail(String(e && e.message || e)); });
    });

} else {
    print("usage: wui-client-check.js live|origin|anon|login <host:port> [origin|token] [cookie]");
    exit(2);
}
