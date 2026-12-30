// A client by hand that asks for the log of a device, of which its login may see only a part
// (plans/021-remote-authz.md §4.4). The device writes to "qml" all the time.
//
//   qorejs rung5-authz-log.js <host:port> <expect> <token> [filtersJSON]
//     expect = none | some    whether records may arrive
//     filtersJSON             what to ask for (default: all)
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
