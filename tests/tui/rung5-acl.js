// A client by hand that asks a device for what it must refuse (plans/009-tui-remote.md §10.7,
// docs/tui/15-device-state.md). What is generated from a device cannot ask for such things: only
// this checks the lists that keep a stranger out.
//
//   qorejs tests/tui/rung5-acl.js <host:port> [hold-ms]
//
// hold-ms: how long it stays connected, while another client is served.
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

// Sends, waits for the first frame that `match` takes, calls `check`. Without `match` nothing is
// expected: the answer to the next step shows that the device is still there.
var steps = [
    { name: "positive control: a declared method answers",
      call: { method: "echo", args: ["a", "b"] },
      check: function (f) { ok(f.value === "a:b" && !f.error, "echo() -> " + JSON.stringify(f.value)); } },

    { name: "a device-side throw comes back as ret.error",
      call: { method: "boom", args: [] },
      check: function (f) { ok(/kaboom/.test(f.error || ""), "boom() -> error " + JSON.stringify(f.error)); } },

    { name: "an inherited QObject slot is NOT callable",
      call: { method: "deleteLater", args: [] },
      check: function (f) { ok(/no method/.test(f.error || ""), "deleteLater() refused: " + JSON.stringify(f.error)); } },

    { name: "a document-internal (_-prefixed) method is NOT callable",
      // `_` holds for methods, too.
      call: { method: "_secret", args: [] },
      check: function (f) { ok(/no method/.test(f.error || ""), "_secret() refused: " + JSON.stringify(f.error)); } },

    { name: "a callable property outside the method list is NOT callable",
      // A property that is a Timer.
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

    // --- what must not end the device ---
    { name: "malformed JSON is ignored", send: "{ this is not json" },
    { name: "an unknown frame type is ignored", send: { t: "bogus", id: 0 } },
    { name: "a call with no args array is tolerated", send: { t: "call", rid: 9001, id: 0, method: "getLed" } },

    // --- the log: a client says what it wants, not what may be sent (§6.4) ---
    { name: "a logfilter cannot un-mute the device host's own narration",
      // The host's own log has method names and paths in it. A category that is named beats the
      // rule that keeps it back, and its name is easy to guess (quirk #35). Checked in done().
      send: { t: "logfilter", "default": "dbg",
              filters: { "serve-state-host": "dbg", "default": "dbg",
                         "*": "dbg" } } },

    { name: "the device still answers after all of that",
      call: { method: "echo", args: ["still", "alive"] },
      check: function (f) {
          ok(f.value === "still:alive", "echo() after junk -> " + JSON.stringify(f.value));
          // What is written comes back to all others: nothing did.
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
    // The log comes a turn later than the answers.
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
        // For the other client.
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
    // Now all has been sent that comes by itself.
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
