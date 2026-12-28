// One change, N tabs (plans/033-wui-web-app.md §6): how long until the last of them shows
// it? Driven by wui-fanout-probe.sh. One tab is a whole browser (lib/web/wui.js on the fake
// DOM) and does the changes; the others only take the time at which a frame arrives.
//
//   qorejs wui-fanout-probe.js <host:port> <tabs> <path of the tabs> <rounds> <pid of the server>
var Q = require('qore:httpserver');
var Wui = require('../../lib/web/wui.js');
var Dom = require('./fake-dom.js');
var bind = argv[1], tabs = Number(argv[2]), path = argv[3], rounds = Number(argv[4]), pid = argv[5];
var clock = new QElapsedTimer(); clock.start();
function now() { return clock.nsecsElapsed() / 1e6; }
function cpu() {        // ms of the server so far (a tick is 10 ms)
    var file = new QFile("/proc/" + pid + "/stat");
    file.open(QIODevice.ReadOnly);
    var f = file.readAll().toString().split(") ")[1].split(" ");
    file.close();
    return (Number(f[11]) + Number(f[12])) * 10;
}

var hello = [];                     // what a browser says first
function BrowserWS(url) {
    var self = this, ws = new Q.WebSocket();
    this.readyState = 0;
    ws.connected.connect(function () { self.readyState = 1; if (self.onopen) self.onopen({}); });
    ws.message.connect(function (t) { self.onmessage({ data: t }); });
    ws.closed.connect(function () { print("FAIL the first tab was closed"); exit(1); });
    this.send = function (t) { if (hello) hello.push(t); ws.send(t); };
    this.close = function () {};
    ws.open(url, { headers: { "Origin": "http://" + bind } });
}
var doc = new Dom.FakeDocument(), win = new Dom.FakeWindow("/ticket/1");
Wui.connect({ url: "ws://" + bind + "/wui", WebSocket: BrowserWS, document: doc, root: doc.root, window: win, debounce: 0 });
function el(tag, text) { return Dom.all(doc.root, function (e) { return e.tagName === tag && (!text || e.text() === text); })[0]; }

var last = [], open = 0, frames = 0, bytes = 0;
function listen(i) {
    var ws = new Q.WebSocket();
    ws.connected.connect(function () {
        open++;
        hello.forEach(function (t) { ws.send(t.split("/ticket/1").join(path)); });
    });
    ws.message.connect(function (t) { last[i] = now(); frames++; bytes += t.length; });
    ws.closed.connect(function () { print("FAIL a tab was closed"); exit(1); });
    ws.open("ws://" + bind + "/wui", { headers: { "Origin": "http://" + bind } });
}
function middle(a) { return a.slice().sort(function (x, y) { return x - y; })[Math.floor(a.length / 2)]; }

setTimeout(function () {
    var said = hello; hello = said.slice();
    for (var i = 0; i < tabs; i++) listen(i);
    setTimeout(function () { try { measure(); } catch (e) { print("FAIL " + e); exit(1); } }, 1500 + tabs * 15);
}, 500);

function measure() {
    if (open !== tabs) { print("FAIL " + open + " of " + tabs + " tabs"); exit(1); return; }
    var firsts = [], lasts = [], n = -1, before;
    (function round() {
        if (n++ === rounds) {
            var line = [tabs, path].concat(lasts.length ? [middle(firsts).toFixed(0), middle(lasts).toFixed(0),
                                                           Math.max.apply(null, lasts).toFixed(0)] : ["-", "-", "-"],
                        ((cpu() - before) / rounds).toFixed(0), (frames / rounds / tabs).toFixed(1), (bytes / rounds / tabs).toFixed(0));
            print("ROW " + line.join(" "));
            exit(0);
            return;
        }
        // Round 0 is not counted: it brings the number of tickets, which the script has
        // put into the file, to all tabs.
        if (n === 1) { firsts = []; lasts = []; frames = 0; bytes = 0; before = cpu(); }
        var t0 = now();
        last = [];
        el("TEXTAREA").value = "comment " + n;
        el("TEXTAREA").dispatch("input");
        var form = el("BUTTON", "Add comment");
        while (form.tagName !== "FORM") form = form.parentNode;
        form.dispatch("submit");
        setTimeout(function () {
            var times = last.filter(function (t) { return t; }).map(function (t) { return t - t0; });
            if (times.length === tabs) { firsts.push(Math.min.apply(null, times)); lasts.push(Math.max.apply(null, times)); }
            else if (times.length) print("FAIL " + times.length + " of " + tabs + " tabs heard of it");
            round();
        }, 1000);
    })();
}
