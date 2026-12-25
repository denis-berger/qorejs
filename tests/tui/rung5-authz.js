// Raw-protocol client for the per-peer authorization tests
// (plans/021-remote-authz.md). Speaks the wire DIRECTLY (one `qore:httpserver`
// WebSocket, hand-built JSON frames) — no proxy module, no relay — so it can
// exercise the host's hello/welcome handshake and the four enforcement points
// the way a hostile peer would.
//
//   qorejs rung5-authz.js <host:port> <mode>
//
//   mode = ro | ops | admin   authenticate as that principal, assert its
//                             projected iface + inbound enforcement
//         = bad               present a wrong token, expect unauthorized + close
//         = proto             present "constructor" (an Object.prototype key) as
//                             the token — must be refused like any other bad one
//         = nohello           connect and say nothing, expect the hello-timeout drop
//
// The token↔principal map is the test constant the host also uses
// (QOREJS_REMOTE_TOKENS='admin:s3cr3t,ops:0psT0ken,ro:public').
//
// No async/await (V4, quirk #2) — a step queue over plain callbacks.
var { WebSocket } = require('qore:httpserver');

var bind = argv[1] || "";
var mode = argv[2] || "";
if (!bind || !mode) { print("usage: qorejs rung5-authz.js <host:port> <ro|ops|admin|bad|nohello>"); exit(1); }

var TOKENS = { ro: "public", ops: "0psT0ken", admin: "s3cr3t" };

var fails = 0;
function ok(cond, msg) {
    if (cond) print("PASS " + msg);
    else { print("FAIL " + msg); fails++; }
}

function main() {
    if (mode === "nohello") return runNoHello();
    if (mode === "bad") return runBad("definitely-wrong", "bad token");
    if (mode === "proto") return runBad("constructor", "Object.prototype key as token");
    return runRole(mode);
}

// Connect and say nothing — the host's hello window should drop us. Success is
// being CLOSED (before our backstop fires); a server that never times out fails.
function runNoHello() {
    var ws = new WebSocket();
    var done = false;
    var guard = setTimeout(function () {
        if (!done) { print("FAIL no-hello peer was NOT dropped"); exit(1); }
    }, 8000);
    var keepalive = setInterval(function () {}, 1000);   // hold the loop until the drop
    ws.closed.connect(function (code) {
        done = true; clearTimeout(guard); clearInterval(keepalive);
        ok(true, "no-hello peer was dropped (code " + code + ")");
        print("RUNG5 AUTHZ ALL PASS");
        exit(0);
    });
    ws.error.connect(function (e) { print("FAIL transport: " + e); exit(1); });
    ws.open("ws://" + bind + "/device");
}

// Present a wrong token — expect {t:error,code:unauthorized} then close, with
// nothing else on the wire first. `proto` mode presents a token that names an
// inherited Object.prototype member instead: on a plain-object principal table
// that lookup returns a truthy function, which welcomed the peer, cleared its
// hello timeout and attached an UNRESTRICTED log backend. The table is
// null-prototype and the lookup is own-property + shape-checked, so this must be
// indistinguishable from any other bad token.
function runBad(token, label) {
    var ws = new WebSocket();
    var sawUnauthorized = false;
    var leaked = [];
    var guard = setTimeout(function () { print("FAIL timeout"); exit(1); }, 10000);
    ws.connected.connect(function () {
        ws.send(JSON.stringify({ t: "hello", token: token, proto: 1 }));
    });
    ws.message.connect(function (text) {
        var f; try { f = JSON.parse(text); } catch (e) { return; }
        if (f.t === "error" && f.code === "unauthorized") sawUnauthorized = true;
        else leaked.push(f.t);
    });
    ws.closed.connect(function () {
        clearTimeout(guard);
        ok(sawUnauthorized, label + " -> unauthorized before close");
        ok(leaked.length === 0, label + " -> nothing else on the wire (saw " +
                                JSON.stringify(leaked) + ")");
        // `return` after exit(1): exit() is DEFERRED (quirk #7), so without it the
        // ALL PASS line below still prints and the harness greps a false green.
        if (fails) { print("RUNG5 AUTHZ FAILED (" + fails + ")"); exit(1); return; }
        print("RUNG5 AUTHZ ALL PASS");
        exit(0);
    });
    ws.error.connect(function (e) { print("FAIL transport: " + e); exit(1); });
    ws.open("ws://" + bind + "/device");
}

// Authenticate as `role`, assert the projected iface + the inbound enforcement.
function runRole(role) {
    var token = TOKENS[role];
    if (!token) { print("FAIL unknown mode " + role); exit(1); }

    var ws = new WebSocket();
    var guard = setTimeout(function () { print("FAIL timeout"); exit(1); }, 10000);
    var started = false;
    var ridc = 0;

    // Role-specific expectations for the projected iface.
    var IFACE = {
        ro:   { props: ["systemDescription", "cpuTemperature", "model", "ledOn"],
                noProps: ["secret"], ledOnWritable: false,
                methods: ["echo"], noMethods: ["toggleLed", "reboot"],
                noSignals: ["temperatureAlarm"] },
        ops:  { props: ["systemDescription", "cpuTemperature", "model", "ledOn"],
                noProps: ["secret"], ledOnWritable: true,
                methods: ["echo", "toggleLed"], noMethods: ["reboot"],
                signals: ["temperatureAlarm"] },
        admin:{ props: ["systemDescription", "cpuTemperature", "model", "ledOn", "secret"],
                noProps: [], ledOnWritable: true,
                methods: ["echo", "toggleLed", "reboot"], noMethods: [],
                signals: ["temperatureAlarm"] }
    };

    // Per-role inbound steps. send a frame, match the first reply `match`
    // accepts, run `check`. A step with no match is fire-and-forget. A successful
    // `set` has NO reply (the NOTIFY broadcast is provenance-suppressed for the
    // writer), so a write is verified by a follow-up read-back call, not by a
    // broadcast — same trick as rung5-check.qml's getLed() read-back.
    var stepsByRole = {
        ro: [
            { name: "ro: write-denied on a readable prop is forbidden",
              send: { t: "set", id: 0, name: "ledOn", value: true },
              match: function (f) { return f.t === "error"; },
              check: function (f) { ok(f.code === "forbidden" && f.name === "ledOn",
                                       "set ledOn -> forbidden: " + JSON.stringify(f.code)); } },
            { name: "ro: a read-denied prop is hidden (no property)",
              send: { t: "set", id: 0, name: "secret", value: "x" },
              match: function (f) { return f.t === "error"; },
              check: function (f) { ok(/no property secret/.test(f.msg || ""),
                                       "set secret -> hidden: " + JSON.stringify(f.msg)); } },
            { name: "ro: an exec-denied method is hidden (no method)",
              call: { method: "reboot", args: [] },
              check: function (f) { ok(/no method reboot/.test(f.error || ""),
                                       "call reboot -> hidden: " + JSON.stringify(f.error)); } },
            { name: "ro: a permitted method still answers",
              call: { method: "echo", args: ["a", "b"] },
              check: function (f) { ok(f.value === "a:b", "echo -> " + JSON.stringify(f.value)); } }
        ],
        ops: [
            { name: "ops: may write ledOn (no reply expected)",
              send: { t: "set", id: 0, name: "ledOn", value: true } },
            { name: "ops: write landed — toggleLed reads it back as false",
              call: { method: "toggleLed", args: [] },
              check: function (f) { ok(f.value === false, "toggleLed -> " + JSON.stringify(f.value) +
                                       " (proves the ledOn=true write applied)"); } },
            { name: "ops: reboot is still hidden",
              call: { method: "reboot", args: [] },
              check: function (f) { ok(/no method reboot/.test(f.error || ""),
                                       "call reboot -> hidden: " + JSON.stringify(f.error)); } },
            { name: "ops: secret is still hidden",
              send: { t: "set", id: 0, name: "secret", value: "x" },
              match: function (f) { return f.t === "error"; },
              check: function (f) { ok(/no property secret/.test(f.msg || ""),
                                       "set secret -> hidden"); } }
        ],
        admin: [
            { name: "admin: may write secret (no reply expected)",
              send: { t: "set", id: 0, name: "secret", value: "set-by-admin" } },
            { name: "admin: write landed — getSecret reads it back",
              call: { method: "getSecret", args: [] },
              check: function (f) { ok(f.value === "set-by-admin",
                                       "getSecret -> " + JSON.stringify(f.value)); } },
            { name: "admin: may call reboot",
              call: { method: "reboot", args: [] },
              check: function (f) { ok(f.value === "rebooting", "reboot -> " + JSON.stringify(f.value)); } }
        ]
    };
    var steps = stepsByRole[role];
    var si = 0;

    function pump() {
        if (si >= steps.length) return finish();
        var s = steps[si];
        if (s.call) {
            s.rid = ++ridc;
            s.match = function (f) { return f.t === "ret" && f.rid === s.rid; };
            ws.send(JSON.stringify({ t: "call", rid: s.rid, id: 0,
                                     method: s.call.method, args: s.call.args }));
        } else {
            ws.send(JSON.stringify(s.send));
        }
        if (!s.match) { si++; pump(); }
    }

    function finish() {
        if (fails) { print("RUNG5 AUTHZ FAILED (" + fails + ")"); exit(1); return; }
        print("RUNG5 AUTHZ ALL PASS");
        ws.close(1000, "done");
        exit(0);
    }

    ws.error.connect(function (e) { print("FAIL transport: " + e); exit(1); });
    ws.closed.connect(function (code) {
        if (si < steps.length) { print("FAIL device closed early (code " + code + ")"); exit(1); }
    });
    ws.connected.connect(function () {
        ws.send(JSON.stringify({ t: "hello", token: token, proto: 1 }));
    });

    ws.message.connect(function (text) {
        var f; try { f = JSON.parse(text); } catch (e) { return; }

        if (f.t === "welcome") {
            ok(f.principal === role && f.role === role,
               "welcome as " + role + " (got principal=" + f.principal + " role=" + f.role + ")");
            return;
        }
        // Pre-handshake (before dump): iface/dump are the go-signal, anything
        // else unexpected. POST-handshake an error is a legitimate step reply
        // (forbidden / no property), so it flows to the step matcher below.
        if (!started) {
            if (f.t === "error") {
                print("FAIL unexpected error: " + JSON.stringify(f)); fails++; return;
            }
            if (f.t === "iface") {
                var exp = IFACE[role];
                var pnames = (f.iface.properties || []).map(function (p) { return p.name; });
                var mnames = (f.iface.methods || []).map(function (m) { return m.name; });
                var snames = (f.iface.signals || []).map(function (s) { return s.name; });
                exp.props.forEach(function (n) {
                    ok(pnames.indexOf(n) >= 0, role + " iface carries " + n);
                });
                exp.noProps.forEach(function (n) {
                    ok(pnames.indexOf(n) < 0, role + " iface HIDES " + n);
                });
                var led = (f.iface.properties || []).filter(function (p) { return p.name === "ledOn"; })[0];
                ok(!!led && led.writable === exp.ledOnWritable,
                   role + " ledOn.writable === " + exp.ledOnWritable +
                   " (got " + (led ? led.writable : "absent") + ")");
                (exp.methods || []).forEach(function (n) {
                    ok(mnames.indexOf(n) >= 0, role + " iface carries method " + n);
                });
                exp.noMethods.forEach(function (n) {
                    ok(mnames.indexOf(n) < 0, role + " iface HIDES method " + n);
                });
                (exp.signals || []).forEach(function (n) {
                    ok(snames.indexOf(n) >= 0, role + " iface carries signal " + n);
                });
                (exp.noSignals || []).forEach(function (n) {
                    ok(snames.indexOf(n) < 0, role + " iface HIDES signal " + n);
                });
                return;
            }
            if (f.t === "dump") {
                started = true;
                clearTimeout(guard);
                guard = setTimeout(function () { print("FAIL timeout at step " + si); exit(1); }, 10000);
                pump();
                return;
            }
            return;
        }
        // started: ret/prop/error flow to the step matcher.
        var s = steps[si];
        if (!s || !s.match || !s.match(f)) return;
        s.check(f);
        si++;
        pump();
    });

    ws.open("ws://" + bind + "/device");
}

main();
