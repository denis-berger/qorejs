// Raw-protocol client for the rung-5 device-state seam — the ACL/negative half
// (plans/009-tui-remote.md §10.7). Speaks the wire DIRECTLY (one `qore:httpserver`
// WebSocket, hand-built JSON frames), with no proxy module and no relay.
//
//   qorejs tests/tui/rung5-acl.js <host:port> [hold-ms]
//
// Why raw: the generated proxy can only emit legal frames — it declares exactly
// the members the device published, so it can never ASK for a dropped property,
// an undeclared method or a read-only write. The device's allow-lists are
// therefore unreachable from the proxy path, and only a hostile client tests
// them. This is the seam's security surface (docs/tui/15-device-state.md
// "Security"): a `set` writes device state and a `call` invokes device code.
//
// `hold-ms` keeps the socket open after the checks pass, so the runner can bring
// up a SECOND client while this one holds a session (§10.5 multi-client): a
// hostile peer must not be able to deny service to a well-behaved one.
//
// No async/await (V4, quirk #2) — a step queue over plain callbacks.
var { WebSocket } = require('qore:httpserver');

var bind = argv[1] || "";
var hold = parseInt(argv[2] || "0", 10);
if (!bind) { print("usage: qorejs rung5-acl.js <host:port> [hold-ms]"); exit(1); }

var fails = 0;
function ok(cond, msg) {
    if (cond) print("PASS " + msg);
    else { print("FAIL " + msg); fails++; }
}

var propFrames = [];        // every {t:"prop"} seen, for the "no silent write" check
var logFrames = [];         // every {t:"log"} seen, for the narration-leak check
var ridc = 0;

// Each step: send a frame, then wait for the first inbound frame `match`
// accepts. `check` runs on it; then the queue advances. A step with no `match`
// is fire-and-forget (nothing is expected back — the next step's own reply is
// the barrier that proves the server survived it).
var steps = [
    { name: "positive control: a declared method answers",
      call: { method: "echo", args: ["a", "b"] },
      check: function (f) { ok(f.value === "a:b" && !f.error, "echo() -> " + JSON.stringify(f.value)); } },

    { name: "a device-side throw comes back as ret.error",
      call: { method: "boom", args: [] },
      check: function (f) { ok(/kaboom/.test(f.error || ""), "boom() -> error " + JSON.stringify(f.error)); } },

    // --- the ACL proper ---
    { name: "an inherited QObject slot is NOT callable",
      call: { method: "deleteLater", args: [] },
      check: function (f) { ok(/no method/.test(f.error || ""), "deleteLater() refused: " + JSON.stringify(f.error)); } },

    { name: "a document-internal (_-prefixed) method is NOT callable",
      // The convention that keeps `_tick` off the wire has to cover METHODS
      // too: the published list is an ACL, and a device's private helpers are
      // precisely what a hostile peer would reach for. The generated proxy
      // drops `_` names, so a call for one can only come from a raw client.
      call: { method: "_secret", args: [] },
      check: function (f) { ok(/no method/.test(f.error || ""), "_secret() refused: " + JSON.stringify(f.error)); } },

    { name: "a callable property outside the method list is NOT callable",
      // `_tick` is a real property holding a Timer: without the allow-list an
      // inbound `call` would reach whatever the device object happens to carry.
      call: { method: "_tick", args: [] },
      check: function (f) { ok(/no method/.test(f.error || ""), "_tick() refused: " + JSON.stringify(f.error)); } },

    { name: "a dropped (non-streamed) property is not writable",
      send: { t: "set", id: 0, name: "_tick", value: 1 },
      match: function (f) { return f.t === "error"; },
      check: function (f) { ok(/no property _tick/.test(f.msg || ""), "set _tick refused: " + JSON.stringify(f.msg)); } },

    { name: "a device-side readonly property is not writable",
      send: { t: "set", id: 0, name: "model", value: "PWNED" },
      match: function (f) { return f.t === "error"; },
      check: function (f) { ok(/read-only/.test(f.msg || ""), "set model refused: " + JSON.stringify(f.msg)); } },

    // --- robustness: a hostile client must not be able to kill the device ---
    { name: "malformed JSON is ignored", send: "{ this is not json" },
    { name: "an unknown frame type is ignored", send: { t: "bogus", id: 0 } },
    { name: "a call with no args array is tolerated", send: { t: "call", rid: 9001, id: 0, method: "getLed" } },

    // --- the log channel is a subscription, not a publishing switch (§6.4) ---
    { name: "a logfilter cannot un-mute the device host's own narration",
      // The host mutes its OWN category on the log backend: the ▶/◀ frame
      // echoes carry method names, args and the device's path. Per-backend
      // rules are additive and an exact key beats a mute, so a peer naming that
      // category would re-enable them unless the mute is re-asserted after the
      // client's rules. The category is this host FILE's stem (quirk #35), i.e.
      // guessable — which is the whole attack. Fire-and-forget; the assertion is
      // the narration check in done().
      send: { t: "logfilter", "default": "dbg",
              filters: { "serve-state-host": "dbg", "default": "dbg",
                         "*": "dbg" } } },

    { name: "the device still answers after all of that",
      call: { method: "echo", args: ["still", "alive"] },
      check: function (f) {
          ok(f.value === "still:alive", "echo() after junk -> " + JSON.stringify(f.value));
          // The refused writes must not have landed: `model` never changed, so
          // no NOTIFY, so no prop frame for it. (A `set` that wrote through
          // would have streamed one back — the echo suppression only covers the
          // frame the client's own ACCEPTED write causes.)
          var wrote = propFrames.filter(function (p) { return p.name === "model"; });
          ok(wrote.length === 0, "no `model` update leaked (refused writes did not land)");
      } }
];

var si = 0;
function pump() {
    if (si >= steps.length) return done();
    var s = steps[si];
    if (s.call) {
        s.rid = ++ridc;
        s.match = function (f) { return f.t === "ret" && f.rid === s.rid; };
        ws.send(JSON.stringify({ t: "call", rid: s.rid, id: 0,
                                 method: s.call.method, args: s.call.args }));
    } else {
        ws.send(typeof s.send === "string" ? s.send : JSON.stringify(s.send));
    }
    if (!s.match) { si++; pump(); }          // nothing expected back — go on
}

function done() {
    // Log records are DEFERRED one event-loop turn device-side, so the echoes
    // provoked by the frames above trail their answers. Give them a turn to
    // arrive before asserting none did.
    setTimeout(function () {
        var leaked = logFrames.filter(function (r) {
            return /[▶◀▲▼]/.test(String(r.msg));
        });
        ok(leaked.length === 0, "host narration stayed muted through a hostile logfilter" +
                                (leaked.length ? ": " + JSON.stringify(leaked[0].msg) : ""));
        finish();
    }, 400);
}

function finish() {
    if (fails) { print("RUNG5 ACL FAILED (" + fails + ")"); exit(1); return; }
    print("RUNG5 ACL ALL PASS");
    if (hold > 0) {
        // Hold the session open so the runner can bring up a SECOND client
        // alongside this one — a hostile peer must not deny service to a
        // well-behaved one. Nothing else to do here; just outlive it.
        setTimeout(function () { ws.close(1000, "done"); exit(0); }, hold);
        return;
    }
    ws.close(1000, "done");
    exit(0);
}

var guard = setTimeout(function () {
    print("FAIL timeout at step " + si + " (" + (steps[si] ? steps[si].name : "-") + ")");
    exit(1);
}, 10000);

var ws = new WebSocket();
ws.error.connect(function (e) { print("FAIL transport: " + e); exit(1); });
ws.closed.connect(function (code) {
    if (si < steps.length) { print("FAIL device closed early (code " + code + ")"); exit(1); }
});

var started = false;
ws.message.connect(function (text) {
    var f;
    try { f = JSON.parse(text); } catch (e) { return; }
    if (f.t === "prop") propFrames.push(f);
    if (f.t === "log" && f.rec) logFrames.push(f.rec);

    if (f.t === "iface") {
        // The descriptor IS the contract the client generates from — assert the
        // filter before exercising it.
        var names = (f.iface.properties || []).map(function (p) { return p.name; });
        ok(names.indexOf("_tick") < 0, "iface omits the object-valued `_tick` property");
        ok(names.indexOf("model") >= 0, "iface carries `model`");
        var model = (f.iface.properties || []).filter(function (p) { return p.name === "model"; })[0];
        ok(model && model.writable === false, "iface marks `model` non-writable");
        var meths = (f.iface.methods || []).map(function (m) { return m.name; });
        ok(meths.indexOf("deleteLater") < 0, "iface omits inherited QObject slots");
        ok(meths.indexOf("_secret") < 0, "iface omits document-internal methods");
        ok(meths.indexOf("toggleLed") >= 0, "iface carries the public methods");
        return;
    }
    // The dump is the go signal: the device has published everything it will
    // publish unprompted, so from here every frame is an answer to a probe.
    if (f.t === "dump" && !started) { started = true; clearTimeout(guard); guard = setTimeout(function () {
        print("FAIL timeout at step " + si + " (" + (steps[si] ? steps[si].name : "-") + ")");
        exit(1);
    }, 10000); pump(); return; }

    if (!started) return;
    var s = steps[si];
    if (!s || !s.match || !s.match(f)) return;
    s.check(f);
    si++;
    pump();
});

ws.open("ws://" + bind + "/device");
