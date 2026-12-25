#!/usr/bin/env qorejs
// requires: httpserver
// Raw-wire half of test-rung5-robust.sh.
//   qorejs fixtures/rung5-robust.js host:port plain|user|admin
var { WebSocket } = require('qore:httpserver');
var url = "ws://" + argv[1] + "/device", mode = argv[2];
var fails = 0;
function ok(c, msg) { print((c ? "PASS " : "FAIL ") + msg); if (!c) fails++; }
function done() { print(fails ? "ROBUST FAILED" : "ROBUST ALL PASS"); exit(fails ? 1 : 0); }

// ask(steps): send each frame, collect what comes back within 150 ms.
function peer(up) {
    var p = { ws: new WebSocket(), seen: [], open: true };
    p.ws.connected.connect(function () {
        if (mode !== "plain") p.ws.send(JSON.stringify({ t: "hello", token: mode + "-token" }));
    });
    p.ws.message.connect(function (text) {
        var f = JSON.parse(text);
        if (f.t === "iface") p.iface = f.iface;
        if (f.t === "dump") { p.dump = f.props; up(p); return; }
        p.seen.push(f);
    });
    p.ws.closed.connect(function () { p.open = false; });
    p.ws.error.connect(function (e) { print("FAIL socket: " + e); exit(1); });
    p.ws.open(url);
    return p;
}
function ask(p, frame, then) {
    p.seen = [];
    p.ws.send(typeof frame === "string" ? frame : JSON.stringify(frame));
    setTimeout(function () { then(p.seen); }, 150);
}
function run(p, steps, end) {
    if (!steps.length) return end();
    ask(p, steps[0][0], function (seen) { steps[0][1](seen); run(p, steps.slice(1), end); });
}
function call(m, rid) { return { t: "call", rid: rid || 1, id: 0, method: m, args: [] }; }
function ret(seen) { return seen.filter(function (f) { return f.t === "ret"; })[0] || {}; }
function names(l) { return l.map(function (m) { return m.name; }).join(); }

function plain(p) {
    ok("closed" in p.dump && /reboot/.test(names(p.iface.methods)),
       "without principals the hook is not consulted (full surface)");
    run(p, [
        [call("getObject"), function (s) {
            ok(/no JSON form/.test(ret(s).error || ""), "an unsendable return value settles the call with an error"); }],
        [call("ping"), function (s) { ok(p.open && ret(s).value === "pong", "and the peer is still served"); }],
        [call("tie"), function (s) {
            ok(ret(s).value === "tied" && !s.some(function (f) { return f.name === "loose"; }),
               "a circular property value is left out");
            ok(s.some(function (f) { return f.name === "after" && f.value === 1; }), "the change behind it arrives");
            ok(s.filter(function (f) { return f.t === "sig"; }).map(function (f) { return f.args[0]; }).join() === "fine",
               "a signal with such an argument is left out, the next one arrives"); }],
        ["null", function () { }],
        [call("ping"), function (s) { ok(p.open && ret(s).value === "pong", "a `null` frame is ignored"); }]
    ].concat(["toString", "hasOwnProperty", "constructor", ["ping"], null].map(function (m) {
        return [call(m), function (s) { ok(/^no method/.test(ret(s).error || ""), "not a method: " + JSON.stringify(m)); }];
    })), function () {
        peer(function (q) {
            ok(!("loose" in q.dump) && q.dump.after === 1, "a new peer gets the rest of the dump");
            done();
        });
    });
}

function user(p) {
    ok(!("closed" in p.dump) && !/closed/.test(names(p.iface.properties)), "the hook hides a property no rule names");
    ok(!/reboot/.test(names(p.iface.methods)), "... and a method");
    ok("open" in p.dump, "what it allows stays");
    ok(!("after" in p.dump), "a hook that throws denies");
    run(p, [
        [{ t: "set", id: 0, name: "closed", value: 9 }, function (s) {
            ok(s.length === 1 && /^no property/.test(s[0].msg), "set on the hidden property"); }],
        [call("reboot"), function (s) { ok(/^no method/.test(ret(s).error || ""), "call of the hidden method"); }],
        [call("touch"), function (s) {
            ok(s.some(function (f) { return f.name === "open"; }) &&
               !s.some(function (f) { return f.name === "closed"; }), "its changes are not sent either"); }],
        // The host names a source path that does not exist: not for this peer to know.
        [{ t: "srcget" }, function (s) {
            ok(s.length === 1 && s[0].code === "forbidden", "srcget without the capability says only that"); }]
    ], done);
}

function admin(p) {
    ok("closed" in p.dump && /reboot/.test(names(p.iface.methods)), "the hook lets admin through");
    run(p, [[call("reboot"), function (s) { ok(ret(s).value === "rebooting", "call"); }]], done);
}

peer({ plain: plain, user: user, admin: admin }[mode]);
setTimeout(function () { print("FAIL timeout"); exit(1); }, 10000);
