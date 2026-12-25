// requires: httpserver
// Drive a headless Chrome over the DevTools protocol, in REAL time — for the
// Wui smoke tests. `--dump-dom --virtual-time-budget` does not wait for
// WebSocket traffic, so a page that renders only after a round trip (the Wui
// env handshake, a deep link) is snapshotted before it exists — a flake, not a
// page bug. Here we wait for the page's own readiness signal instead.
//
//   qorejs chrome-cdp.js <page-ws-url> <url> <WxH> <out.png|-> [until-js] [timeout-ms]
//
// <page-ws-url> is a target's webSocketDebuggerUrl (the runner opens one with
// `curl -X PUT .../json/new`). Sizes the viewport, navigates, polls `until-js`
// (default: the shell's data-wui-status is "open") and, once true, waits a
// beat for the first paint, prints the page's outerHTML between DOM-BEGIN /
// DOM-END lines and, unless out is "-", writes a PNG screenshot. Exit 1 on
// timeout. The page's console calls print as `CONSOLE <type> <args>` lines
// (outside the DOM block). exit() is deferred (quirk #7): every failure path
// returns.
var Q = require('qore:httpserver');

var wsUrl = argv[1], url = argv[2], size = (argv[3] || "1280x800").split("x");
var out = argv[4] || "-";
var untilJs = argv[5] || "document.documentElement.getAttribute('data-wui-status') === 'open'";
var timeoutMs = Number(argv[6] || 15000);

var ws = new Q.WebSocket(), nextId = 1, waiting = {};
function call(method, params) {
    return new Promise(function (resolve, reject) {
        var id = nextId++;
        waiting[id] = { resolve: resolve, reject: reject };
        ws.send(JSON.stringify({ id: id, method: method, params: params || {} }));
    });
}
var asUser = !!Sys.getenv("CDP_USER");
function evaluate(expr) {
    return call("Runtime.evaluate", { expression: expr, returnByValue: true, userGesture: asUser }).then(function (r) {
        return r.result ? r.result.value : undefined;
    });
}
function sleep(ms) { return new Promise(function (r) { setTimeout(r, ms); }); }
var failed = false;
function fail(msg) { if (failed) return; failed = true; print("CDP FAIL " + msg); exit(1); }
var guard = setTimeout(function () { fail("timeout after " + timeoutMs + " ms"); }, timeoutMs + 5000);

ws.message.connect(function (t) {
    var m = JSON.parse(t);
    if (m.method === "Runtime.consoleAPICalled") {   // the page's console, for greps
        print("CONSOLE " + m.params.type + " " + m.params.args.map(function (a) {
            return a.value !== undefined ? String(a.value) : (a.description || a.type);
        }).join(" "));
        return;
    }
    var w = m.id && waiting[m.id];
    if (!w) return;
    delete waiting[m.id];
    if (m.error) w.reject(new Error(m.error.message)); else w.resolve(m.result || {});
});
ws.error.connect(function (e) { fail("websocket: " + e); });
ws.connected.connect(function () {
    call("Emulation.setDeviceMetricsOverride",
         { width: Number(size[0]), height: Number(size[1]), deviceScaleFactor: 1, mobile: Number(size[0]) < 600 })
    .then(function () { return call("Page.enable"); })
    .then(function () { return call("Runtime.enable"); })
    // CDP_USER=1: act like a person at the page — it counts as focused
    // (document.hasFocus(); a headless page is not) and every evaluation as a
    // user gesture, so a click from `until-js` carries transient activation.
    // Chrome writes the clipboard only from a focused document within a fresh
    // click (the capability elements, plans/020-wui.md §9.12a).
    .then(function () {
        return asUser ? call("Emulation.setFocusEmulationEnabled", { enabled: true }) : null;
    })
    .then(function () { return call("Page.navigate", { url: url }); })
    .then(function () {
        var t0 = Date.now();
        return (function poll() {
            return evaluate("!!(" + untilJs + ")").then(function (ok) {
                if (ok) return null;
                if (Date.now() - t0 > timeoutMs) throw new Error("never: " + untilJs);
                return sleep(100).then(poll);
            });
        })();
    })
    .then(function () { return sleep(400); })                 // a CSS transition, the first paint
    .then(function () { return evaluate("document.documentElement.outerHTML"); })
    .then(function (html) {
        print("DOM-BEGIN");
        print(html);
        print("DOM-END");
        if (out === "-") return null;
        return call("Page.captureScreenshot", { format: "png" }).then(function (r) {
            var f = new QFile(out);
            if (!f.open(QIODevice.WriteOnly)) throw new Error("cannot write " + out);
            f.write(Bytes.fromBase64(r.data));
            f.close();
        });
    })
    .then(function () { clearTimeout(guard); print("CDP OK"); exit(0); })
    .catch(function (e) { fail(String(e && e.message || e)); });
});
ws.open(wsUrl, {});
