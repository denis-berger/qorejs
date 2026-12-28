// requires: httpserver
// A Tui Screen served by --serve-web, in a real Chrome. Run by test-wui-screen.sh:
//   qorejs wui-screen-chrome.js <page-ws-url> <url> [folder for pictures]
var Q = require('qore:httpserver');
var ws = new Q.WebSocket(), nextId = 1, waiting = {}, failed = 0;

function call(method, params) {
    return new Promise(function (resolve) {
        var id = nextId++;
        waiting[id] = resolve;
        ws.send(JSON.stringify({ id: id, method: method, params: params || {} }));
    });
}
function sleep(ms) { return new Promise(function (r) { setTimeout(r, ms); }); }
function evaluate(expr) {
    return call("Runtime.evaluate", { expression: expr, returnByValue: true }).then(function (r) {
        return r.exceptionDetails ? "threw " + (r.exceptionDetails.exception || {}).description : r.result && r.result.value;
    });
}
function until(expr, want, what) {
    var end = Date.now() + 5000;
    return (function look() {
        return evaluate(expr).then(function (got) {
            if (JSON.stringify(got) === JSON.stringify(want)) return print("ok: " + what);
            if (Date.now() < end) return sleep(50).then(look);
            failed++;
            print("FAIL: " + what + "\n   got: " + JSON.stringify(got) + "\n  want: " + JSON.stringify(want));
        });
    })();
}
function press(text, modifiers) {
    var k = { key: text, code: "Key" + text.toUpperCase(), windowsVirtualKeyCode: text.toUpperCase().charCodeAt(0), modifiers: modifiers || 0 };
    return call("Input.dispatchKeyEvent", Object.assign({ type: "keyDown" }, k, modifiers ? {} : { text: text })).then(function () {
        return call("Input.dispatchKeyEvent", Object.assign({ type: "keyUp" }, k));
    });
}
function size(width, height) { return call("Emulation.setDeviceMetricsOverride", { width: width, height: height, deviceScaleFactor: 1, mobile: false }); }
function shot(name) {
    if (!argv[3]) return;
    return call("Page.captureScreenshot", { format: "png" }).then(function (r) {
        var f = new QFile(argv[3] + "/" + name + ".png");
        f.open(QIODevice.WriteOnly); f.write(Bytes.fromBase64(r.data)); f.close();
    });
}
var LINE = "document.querySelector('.qore-row').textContent.trimEnd()";
var KEYS = LINE + ".split(', ')[2]";
// What the line says, against the width of the window in characters.
var FITS = "(() => { const c = document.querySelector('.qore-probe').getBoundingClientRect().width / 100, box = document.querySelector('qore-terminal').getBoundingClientRect();" +
           "const n = parseInt(" + LINE + ".split(', ')[3]); return [box.left, box.top, innerWidth - box.width, innerHeight - box.height, Math.abs(n - (innerWidth - 16) / c) < 1]; })()";
var VEIL = "[document.getElementById('wui-veil').className, document.getElementById('wui-veil-text').textContent]";

var steps = [
    function () { return until("window.wui && wui.status", "open", "the page is open"); },
    function () { return until("document.title", "wui-screen", "its title is the name of the file"); },
    function () { return until(FITS, [0, 0, 0, 0, true], "the terminal has the whole window"); },
    function () { return press("a"); },
    function () { return press("b"); },
    function () { return until(KEYS, "2 keys", "keys get there without a click"); },
    function () { return size(1000, 500); },
    function () { return until(FITS, [0, 0, 0, 0, true], "in another size, too"); },
    function () { return shot("screen"); },
    function () { return call("Page.reload"); },
    function () { return sleep(300); },
    function () { return until(KEYS, "2 keys", "a reload finds the same screen"); },
    function () { return press("c"); },
    function () { return until(KEYS, "3 keys", "which goes on"); },
    function () { return press("c", 2); },
    function () { return until(VEIL, ["on", "This program has ended. Reload the page to start it again."], "Ctrl+C ends it, and the page says so"); },
    function () { return shot("screen-ended"); },
    function () { return sleep(1500); },
    function () { return until("wui.status", "ended", "it stays that way"); },
    function () { return call("Page.reload"); },
    function () { return sleep(300); },
    function () { return until(KEYS, "0 keys", "a reload starts it again"); }
];

ws.message.connect(function (t) {
    var m = JSON.parse(t);
    if (m.id && waiting[m.id]) { waiting[m.id](m.result || {}); delete waiting[m.id]; }
});
ws.connected.connect(function () {
    var start = call("Page.enable").then(function () { return size(900, 600); })
        .then(function () { return call("Page.navigate", { url: argv[2] }); });
    steps.reduce(function (p, step) { return p.then(step); }, start).then(function () {
        print(failed ? failed + " failed" : "ALL PASS");
        exit(failed ? 1 : 0);
    }).catch(function (e) { print("FAIL: " + e + "\n" + e.stack); exit(1); });
});
ws.open(argv[1]);
