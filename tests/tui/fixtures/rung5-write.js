#!/usr/bin/env qorejs
// requires: httpserver
// Raw-wire half of test-rung5-write.sh: which frames a writer gets back.
//   qorejs fixtures/rung5-write.js host:port
// `w` writes, `o` only watches. After each write both sockets are given time to
// receive whatever is coming, then the frames of that step are compared.
var { WebSocket } = require('qore:httpserver');
var url = "ws://" + argv[1] + "/device";
var fails = 0;
function same(got, want, msg) {
    got = JSON.stringify(got); want = JSON.stringify(want);
    if (got === want) return print("PASS " + msg);
    print("FAIL " + msg + ": got " + got + ", want " + want);
    fails++;
}

var steps = [
    { name: "temp", value: 50, w: ["hot=true"], o: ["temp=50", "hot=true"],
      msg: "a property derived from the written one reaches the writer; the written one is not echoed" },
    { name: "level", value: 150, w: ["level=100"], o: ["level=100"],
      msg: "a clamped value is sent back to the writer" },
    { name: "whole", value: 7.25, w: ["whole=7"], o: ["whole=7"],
      msg: "a rounded value is sent back to the writer" },
    { name: "whole", value: 7, w: [], o: [],
      msg: "a write that changes nothing causes no frame" },
    { name: "temp", value: { x: 1 }, w: ["error:temp", "temp=50"], o: [],
      msg: "a value of the wrong type: an error, and the value the device kept" },
    { name: "label", value: "é<b>", w: [], o: ["label=\"é<b>\""],
      msg: "an accepted string is not echoed" }
];

function peer(up) {
    var p = { ws: new WebSocket(), seen: [] };
    p.ws.message.connect(function (text) {
        var f = JSON.parse(text);
        if (f.t === "dump") up();
        if (f.t === "prop") p.seen.push(f.name + "=" + JSON.stringify(f.value));
        if (f.t === "error") p.seen.push("error:" + (f.name || f.msg));
    });
    p.ws.error.connect(function (e) { print("FAIL socket: " + e); exit(1); });
    p.ws.open(url);
    return p;
}

var ready = 0, w, o;
function up() { if (++ready === 2) step(0); }
// The two sockets may see one step's frames in a different order than the
// device's bindings ran; only the last value per property counts, sorted.
function settled(seen) {
    var last = {};
    seen.forEach(function (s) { last[s.split("=")[0]] = s; });
    return Object.keys(last).sort().map(function (k) { return last[k]; });
}
function step(i) {
    if (i === steps.length) {
        print(fails ? "RUNG5 WRITE FAILED" : "RUNG5 WRITE ALL PASS");
        exit(fails ? 1 : 0);
        return;
    }
    var s = steps[i];
    w.seen = []; o.seen = [];
    w.ws.send(JSON.stringify({ t: "set", id: 0, name: s.name, value: s.value }));
    setTimeout(function () {
        same(settled(w.seen), s.w.slice().sort(), s.msg);
        same(settled(o.seen), s.o.slice().sort(), "  ... and the other peer sees the result");
        step(i + 1);
    }, 300);
}
w = peer(up);
o = peer(up);
setTimeout(function () { print("FAIL timeout"); exit(1); }, 10000);
