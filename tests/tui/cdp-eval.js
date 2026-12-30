// requires: httpserver
// The value of an expression in a page or a service worker of Chrome:
//
//   qorejs cdp-eval.js <target-ws-url> <expr> [timeout-ms]
//
// Prints `CDP VALUE <json>`, or `CDP FAIL <why>` and exits with 1. Waits for a promise.
var Q = require('qore:httpserver');

var wsUrl = argv[1], expr = argv[2], timeoutMs = Number(argv[3] || 10000);
var ws = new Q.WebSocket(), done = false;
function finish(line, code) { if (done) return; done = true; print(line); exit(code); }
setTimeout(function () { finish("CDP FAIL timeout", 1); }, timeoutMs);

ws.message.connect(function (t) {
    var m = JSON.parse(t);
    if (m.id !== 1) return;
    if (m.error) return finish("CDP FAIL " + m.error.message, 1);
    var r = m.result || {};
    if (r.exceptionDetails) return finish("CDP FAIL " + (r.exceptionDetails.text || "exception"), 1);
    finish("CDP VALUE " + JSON.stringify(r.result ? r.result.value : undefined), 0);
});
ws.error.connect(function (e) { finish("CDP FAIL websocket: " + e, 1); });
ws.connected.connect(function () {
    ws.send(JSON.stringify({ id: 1, method: "Runtime.evaluate",
                             params: { expression: expr, returnByValue: true, awaitPromise: true } }));
});
ws.open(wsUrl, {});
