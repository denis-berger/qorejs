// requires: httpserver
// Loads a page in Chrome and waits until it is ready. --dump-dom does not wait for a WebSocket.
//
//   qorejs chrome-cdp.js <page-ws-url> <url> <WxH> <out.png|-> [until-js] [timeout-ms]
//
// <page-ws-url> is the webSocketDebuggerUrl of a target (`curl -X PUT .../json/new`); without
// `until-js` the page is ready when data-wui-status is "open". Prints the page between DOM-BEGIN and
// DOM-END, what it wrote to its console as `CONSOLE <type> <args>`, and exits with 1 when the
// time is up.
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
    // CDP_USER=1: as if somebody sat at it. The page has the focus, and a click counts as one, which
    // Chrome wants before it writes the clipboard (plans/020-wui.md §9.12a).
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
