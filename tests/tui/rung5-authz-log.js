// Raw client for the per-peer log-grant test (plans/021-remote-authz.md §4.4).
// Authenticates as a principal, then sends a logfilter that tries to subscribe
// to the device's "qml" heartbeat — which the principal's category grant must
// CLAMP. A peer whose grant is empty receives nothing despite asking; one whose
// grant allows it receives the heartbeats.
//
//   qorejs rung5-authz-log.js <host:port> <expect> <token> [filtersJSON]
//     expect = none  ⇒ assert ZERO log frames (grant denied the category)
//     expect = some  ⇒ assert >=1 log frame (grant allowed it)
//     filtersJSON    ⇒ the `filters` object to subscribe with (default: the
//                      heartbeat category plus "*", i.e. ask for everything)
//
// No async/await (V4, quirk #2).
var { WebSocket } = require('qore:httpserver');

var bind = argv[1] || "";
var expect = argv[2] || "";          // "none" | "some"
var token = argv[3] || "";
var filters = argv[4] ? JSON.parse(argv[4]) : { "qml": "dbg", "*": "dbg" };
if (!bind || !expect || !token) {
    print("usage: qorejs rung5-authz-log.js <host:port> <none|some> <token> [filtersJSON]");
    exit(1);
}

var fails = 0;
function ok(cond, msg) { if (cond) print("PASS " + msg); else { print("FAIL " + msg); fails++; } }

var ws = new WebSocket();
var logFrames = [];
var started = false;
var guard = setTimeout(function () { print("FAIL timeout"); exit(1); }, 10000);

ws.error.connect(function (e) { print("FAIL transport: " + e); exit(1); });
ws.connected.connect(function () {
    ws.send(JSON.stringify({ t: "hello", token: token, proto: 1 }));
});

ws.message.connect(function (text) {
    var f; try { f = JSON.parse(text); } catch (e) { return; }
    if (f.t === "log" && f.rec) { logFrames.push(f.rec); return; }
    if (f.t === "welcome") return;
    if (f.t === "error") { print("FAIL unexpected error: " + JSON.stringify(f)); exit(1); }
    if (f.t === "dump" && !started) {
        started = true;
        // Try to subscribe to the heartbeat category AND open the default — the
        // grant must clamp both for a denied principal.
        ws.send(JSON.stringify({ t: "logfilter", "default": "dbg", filters: filters }));
        // Give the deferred device records a moment to arrive (they trail by a
        // loop turn), then assert.
        setTimeout(function () {
            clearTimeout(guard);
            if (expect === "none") {
                ok(logFrames.length === 0,
                   "denied principal received 0 log frames (got " + logFrames.length + ")");
            } else {
                ok(logFrames.length >= 1,
                   "allowed principal received log frames (got " + logFrames.length + ")");
            }
            // `return` after exit(1): exit() is DEFERRED (quirk #7), so without it
            // the ALL PASS line below still prints and the harness greps a false
            // green — which is exactly how an unclamped grant went unnoticed.
            if (fails) { print("RUNG5 AUTHZ-LOG FAILED (" + fails + ")"); exit(1); return; }
            print("RUNG5 AUTHZ-LOG ALL PASS");
            ws.close(1000, "done");
            exit(0);
        }, 1500);
    }
});

ws.open("ws://" + bind + "/device");
