// requires: httpserver
// Wui's Terminal in a real Chrome, with the keys and the mouse of a user. Run by
// test-wui-terminal.sh:  qorejs wui-terminal-check.js <page-ws-url> <url> [folder for pictures]
var Q = require('qore:httpserver');
var ws = new Q.WebSocket(), nextId = 1, waiting = {}, failed = 0, said = [];

function call(method, params) {
    return new Promise(function (resolve, reject) {
        var id = nextId++;
        waiting[id] = { resolve: resolve, reject: reject };
        ws.send(JSON.stringify({ id: id, method: method, params: params || {} }));
    });
}
function sleep(ms) { return new Promise(function (r) { setTimeout(r, ms); }); }
function evaluate(expr) {
    return call("Runtime.evaluate", { expression: expr, returnByValue: true, awaitPromise: true }).then(function (r) {
        return r.exceptionDetails ? "threw " + (r.exceptionDetails.exception || {}).description : r.result.value;
    });
}
// Until `expr` is `want`, for five seconds; after a failure not that long any more.
function until(expr, want, what) {
    var end = Date.now() + (failed ? 1500 : 5000);
    return (function look() {
        return evaluate(expr).then(function (got) {
            if (JSON.stringify(got) === JSON.stringify(want)) return print("ok: " + what);
            if (Date.now() < end) return sleep(50).then(look);
            failed++;
            print("FAIL: " + what + "\n   got: " + JSON.stringify(got) + "\n  want: " + JSON.stringify(want));
        });
    })();
}
var CODES = { Enter: 13, Tab: 9, Escape: 27, Backspace: 8, ArrowLeft: 37 };
function key(name, modifiers) {
    var k = { key: name, code: name, windowsVirtualKeyCode: CODES[name], modifiers: modifiers || 0 };
    if (name.length === 1) { k.windowsVirtualKeyCode = name.toUpperCase().charCodeAt(0); k.code = "Key" + name.toUpperCase(); if (!modifiers) k.text = name; }
    if (name === "Enter") k.text = "\r";
    return call("Input.dispatchKeyEvent", Object.assign({ type: "keyDown" }, k)).then(function () {
        return call("Input.dispatchKeyEvent", Object.assign({ type: "keyUp" }, k, { text: undefined }));
    });
}
function type(text) { return text.split("").reduce(function (p, c) { return p.then(function () { return key(c); }); }, Promise.resolve()); }
function mouse(kind, x, y) {
    return call("Input.dispatchMouseEvent", { type: kind, x: x, y: y, button: "left", buttons: kind === "mouseReleased" ? 0 : 1, clickCount: 1 });
}
// The middle of a text in the terminal `n`.
function place(n, text) {
    return evaluate("(() => { const w = document.createTreeWalker(document.querySelectorAll('.qore-view')[" + n + "], 4); let t;" +
        "while (t = w.nextNode()) { const i = t.data.indexOf('" + text + "'); if (i < 0) continue; const r = document.createRange();" +
        "r.setStart(t, i); r.setEnd(t, i + " + text.length + "); const b = r.getBoundingClientRect(); return [b.left, b.top + b.height / 2, b.width]; } })()");
}
function shot(name) {
    if (!argv[3]) return;
    return call("Page.captureScreenshot", { format: "png" }).then(function (r) {
        var f = new QFile(argv[3] + "/" + name + ".png");
        f.open(QIODevice.WriteOnly); f.write(Bytes.fromBase64(r.data)); f.close();
    });
}
var STATE = "document.getElementById('state').textContent";
function row(n, y) { return "document.querySelectorAll('.qore-view')[" + n + "].querySelectorAll('.qore-row')[" + y + "].textContent.trimEnd()"; }
var FOCUS = "[...document.querySelectorAll('.qore-input')].indexOf(document.activeElement)";
function sameSession() { return "window.wui && wui.status === 'open' && wui._sid === sessionStorage.sid && wui._resumed"; }

var steps = [
    function () { return until("window.wui && wui.status", "open", "the page is open"); },
    function () { return until(row(0, 0) + ".replace(/\\d+/, 'n')", "日本 ▲ n columns", "the screen is drawn"); },
    function () { return until(FOCUS, 0, "focus() of the document leads to the field"); },
    function () { return until("(() => { const [a, b] = [...document.querySelectorAll('.qore-view')[0].querySelectorAll('.qore-w2')].map(e => e.getBoundingClientRect());" +
                               "const c = document.querySelector('.qore-probe').getBoundingClientRect().width / 100; return Math.round((b.left - a.left) / c * 100); })()", 200, "a wide character takes two cells"); },
    function () { return type("abc"); },
    function () { return key("ArrowLeft"); },
    function () { return call("Input.insertText", { text: "é👍" }); },
    function () { return until(STATE + ".split(' ')[2]", "abé👍c", "keys, an arrow, text from elsewhere"); },
    function () { return shot("terminal"); },
    function () { return place(0, "Press"); },
    function (p) { return mouse("mousePressed", p[0] + 8, p[1]).then(function () { return mouse("mouseReleased", p[0] + 8, p[1]); }); },
    function () { return until(STATE + ".split(' ')[3]", "1", "a click"); },
    function () { return key("Enter"); },
    function () { return until(row(0, 3), "clicks: 2", "Enter on the button that has the focus now"); },

    // A reload, and a connection that breaks: the same session, everything drawn again.
    function () { return evaluate("sessionStorage.sid = wui._sid; location.reload()"); },
    function () { return sleep(300); },
    function () { return until(sameSession(), true, "reloaded, the same session"); },
    function () { return until(row(0, 3), "clicks: 2", "the screen is drawn again"); },
    function () { return until(row(1, 0), "log <b>", "the log is there again, as text"); },
    function () { return place(0, "Press"); },
    function (p) { return mouse("mousePressed", p[0] + 8, p[1]).then(function () { return mouse("mouseReleased", p[0] + 8, p[1]); }); },
    function () { return until(row(0, 3), "clicks: 3", "the mouse still works"); },
    function () { return evaluate("wui._resumed = false; wui._ws.close()"); },
    function () { return until(sameSession(), true, "the connection came back"); },
    function () { return evaluate("document.querySelectorAll('.qore-input')[0].focus()"); },
    function () { return key("Enter"); },
    function () { return until(row(0, 3), "clicks: 4", "a key after that"); },

    // Another size.
    function () { return size(500); },
    function () { return until(row(0, 0) + ".split(' ')[2] === " + STATE + ".split(' ')[0] && +" + STATE + ".split(' ')[0] < 65", true, "a narrow window has fewer columns"); },
    function () { return size(1000); },
    function () { return until("+" + STATE + ".split(' ')[0] > 100", true, "and a wide one more"); },

    // Out, without a mouse.
    function () { return key("Tab"); },
    function () { return until(FOCUS, 0, "Tab stays in the terminal"); },
    function () { return key("Escape"); }, function () { return key("Escape"); }, function () { return key("Tab"); },
    function () { return until(FOCUS, 1, "Escape, Escape, Tab goes on to the next"); },
    function () { return type("hi"); }, function () { return key("Enter"); }, function () { return key("c", 2); },
    function () { return until(STATE + ".split(' ')[4]", '"hi\\r\\u0003"', "typed() has it"); },
    function () { return until(row(1, 1), "hi", "what is written is shown"); },

    // Text of a terminal that does not want the mouse can be selected and copied.
    function () { return place(1, "log"); },
    function (p) {
        return mouse("mousePressed", p[0] + 1, p[1]).then(function () { return mouse("mouseMoved", p[0] + p[2] - 1, p[1]); })
            .then(function () { return mouse("mouseReleased", p[0] + p[2] - 1, p[1]); });
    },
    function () { return until("String(getSelection())", "log", "selected with the mouse"); },
    function () { return evaluate("document.addEventListener('copy', e => window.copied = e.defaultPrevented && e.clipboardData.getData('text/plain'))"); },
    function () { return evaluate("document.execCommand('copy')"); },
    function () { return until("window.copied", "log", "and copied"); },
    function () { return type("x"); },
    function () { return until(STATE + ".split(' ')[4]", '"hi\\r\\u0003x"', "typing goes on after a selection"); },

    // The field is where the cursor is, and one at the edge must not scroll the terminal.
    function () { return evaluate("document.activeElement.blur()"); },
    function () { return evaluate("(() => { const t = document.querySelectorAll('qore-terminal')[1], n = Math.floor((t.clientWidth - 16) / (t.querySelector('.qore-probe').getBoundingClientRect().width / 100));" +
                                  "t.querySelector('.qore-input').focus(); return n; })()"); },
    function (columns) { return call("Input.insertText", { text: new Array(columns - 1).join("m") }); },
    function () { return until(row(1, 2) + ".length > 80", true, "a line up to the edge"); },
    function () { return evaluate("document.activeElement.blur(); document.querySelectorAll('.qore-input')[1].focus()"); },
    function () { return key("y"); },
    function () { return until("document.querySelectorAll('qore-terminal')[1].scrollLeft", 0, "and nothing moves"); },
    function () {
        if (said.length) { failed++; print("FAIL: on the console:\n  " + said.join("\n  ")); }
    }
];
function size(w) { return call("Emulation.setDeviceMetricsOverride", { width: w, height: 700, deviceScaleFactor: 1, mobile: false }); }

ws.message.connect(function (t) {
    var m = JSON.parse(t), w = waiting[m.id];
    if (m.method === "Runtime.consoleAPICalled" && /error|warning/.test(m.params.type))
        said.push(m.params.args.map(function (a) { return a.value || a.description; }).join(" "));
    if (m.method === "Runtime.exceptionThrown") said.push(m.params.exceptionDetails.exception.description);
    if (!w) return;
    delete waiting[m.id];
    if (m.error) w.reject(new Error(m.error.message)); else w.resolve(m.result);
});
setTimeout(function () { print("FAIL: too slow"); exit(1); }, 50000);
ws.connected.connect(function () {
    var start = Promise.all([call("Page.enable"), call("Runtime.enable"), size(900)]).then(function () { return call("Page.navigate", { url: argv[2] }); });
    steps.reduce(function (p, step) { return p.then(step); }, start).then(function () {
        print(failed ? failed + " failed" : "ALL PASS");
        exit(failed ? 1 : 0);
    }).catch(function (e) { print("FAIL: " + e + "\n" + e.stack); exit(1); });
});
ws.open(argv[1]);
