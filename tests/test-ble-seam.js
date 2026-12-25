#!/usr/bin/env qorejs
// requires: bluetooth dbus httpserver
// `--serve-state <doc> --ble`: the state seam over a BLE GATT link
// (app/qorejs/ble-seam.js, plans/027-wui-local-home.md §8.3). No radio: the host
// runs with QOREJS_BLE_BUS=session (no BlueZ there — registration fails, the
// exported tree stays) and this test plays BlueZ + the central with gdbus:
// RX reads/writes carry the `device` and `mtu` options BlueZ would add, TX
// notifications are read back with gdbus monitor and decoded with
// lib/ble-frames.js.
var t = require("../lib/test");
var F = require("../lib/ble-frames");

var BIN = Sys.getenv("QOREJS_BIN") || __dirname + "/../build/qorejs";
var DOC = __dirname + "/../examples/device/device.qml";
var DEV = "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_01";
var OTHER = "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_02";
var C = "org.bluez.GattCharacteristic1.";
var guard = setTimeout(function () { console.error("FAIL: timeout"); exit(1); }, 30000);

function has(s, needle) { return String(s).indexOf(needle) !== -1; }

function run(argv, cb) {
    var p = new QProcess(), out = "";
    p.setProcessChannelMode(QProcess.MergedChannels);
    p.readyRead.connect(function () { out += p.readAllStandardOutput().toString(); });
    p.finished.connect(function () { cb(out.trim()); });
    p.start(argv[0], argv.slice(1));
    return p;
}

var host = new QProcess(), hostOut = "", dest = "", tree = "";
host.setProcessChannelMode(QProcess.MergedChannels);
host.readyRead.connect(function () {
    hostOut += host.readAllStandardOutput().toString();
    var m = /ble: test bus (\S+) tree (\S+)/.exec(hostOut);
    if (m && !dest) { dest = m[1]; tree = m[2]; begin(); }
});
host.start("/usr/bin/env", ["QOREJS_BLE_BUS=session", "QOREJS_REMOTE_TOKENS=phone:s3cret",
                            BIN, "--serve-state", DOC, "127.0.0.1:0", "--ble"]);

function call(path, method, args) {
    return ["gdbus", "call", "--session", "--timeout", "5", "--dest", dest,
            "--object-path", path, "--method", method].concat(args || []);
}
function opts(dev, mtu, extra) {
    return "{'device': <objectpath '" + dev + "'>, 'mtu': <uint16 " + mtu + ">" + (extra || "") + "}";
}
function bytesArg(u8) {
    var a = [];
    for (var i = 0; i < u8.length; i++) a.push("0x" + (u8[i] < 16 ? "0" : "") + u8[i].toString(16));
    return "[byte " + a.join(", ") + "]";
}
var upEnc = new F.Encoder();         // ONE per link: seq runs across frames
function writeFrame(dev, text, steps, key) {
    upEnc.encode(text, F.payloadMax(64, true)).forEach(function (c, i) {
        steps.push([key + i, call(RX, C + "WriteValue",
                                  [bytesArg(c), opts(dev, 64, ", 'type': <'command'>")])]);
    });
}
// Every TX notification in a gdbus monitor log -> Uint8Array chunks, in order.
function notifications(log) {
    var out = [];
    String(log).split("\n").forEach(function (line) {
        if (line.indexOf(TX + ":") !== 0) return;
        var m = /'Value': <\[byte ([^\]]*)\]>/.exec(line);
        if (m) out.push(new Uint8Array(m[1].split(", ").map(function (h) { return parseInt(h, 16); })));
    });
    return out;
}

var RX = "", TX = "";
function sequence(steps, done) {
    var got = {};
    (function next(i) {
        if (i === steps.length) { done(got); return; }
        if (typeof steps[i] === "function") { steps[i](); setTimeout(function () { next(i + 1); }, 100); return; }
        run(steps[i][1], function (out) { got[steps[i][0]] = out; next(i + 1); });
    })(0);
}

var monitor = null, monitorOut = "";
function begin() {
    RX = tree + "/service0/char0";
    TX = tree + "/service0/char1";
    monitor = run(["gdbus", "monitor", "--session", "--dest", dest],
                  function (out) { monitorOut = out; });
    var steps = [
        ["early-write", call(RX, C + "WriteValue", ["[byte 0x80]", opts(DEV, 64)])],
        ["early-read", call(RX, C + "ReadValue", [opts(DEV, 64)])],
        ["sub", call(TX, C + "StartNotify")],
        ["hs", call(RX, C + "ReadValue", [opts(DEV, 64)])],
        ["foreign", call(RX, C + "ReadValue", [opts(OTHER, 64)])]
    ];
    writeFrame(DEV, JSON.stringify({ t: "hello", token: "s3cret", proto: 1 }), steps, "hello");
    steps.push(function () {});
    writeFrame(DEV, JSON.stringify({ t: "call", rid: 7, id: 0, method: "echo",
                                     args: ["grüße", "🌡️"] }), steps, "call");
    steps.push(function () {}, function () {});
    // The PHY control frame: handled by the seam, never shown to the host.
    // "5m" is outside the allow-list; "coded" is allowed but this fake
    // central has no HCI link, so the device answers with an error too.
    writeFrame(DEV, JSON.stringify({ t: "blephy", want: "5m" }), steps, "phy-bad");
    writeFrame(DEV, JSON.stringify({ t: "blephy", want: "coded/s8" }), steps, "phy-ok");
    steps.push(function () {}, function () {}, function () {});
    // A lost chunk (seq 0 again where 2+ is due): refused, link closed.
    steps.push(["gap", call(RX, C + "WriteValue", ["[byte 0x80, 0x7b, 0x7d]", opts(DEV, 64)])]);
    steps.push(function () {});
    steps.push(["after-gap", call(RX, C + "WriteValue", ["[byte 0x80]", opts(DEV, 64)])]);
    sequence(steps, function (got) {
        monitor.kill();
        setTimeout(function () { check(got); }, 200);
    });
}

function check(got) {
    t.run("handshake gating", function () {
        t.ok(has(got["early-write"], "NotPermitted"), "write before handshake (" + got["early-write"] + ")");
        t.ok(has(got["early-read"], "NotPermitted") && has(got["early-read"], "subscribe"),
             "handshake before subscribe (" + got["early-read"] + ")");
        t.equal(got.sub, "()", "StartNotify");
        var m = /\[byte ([^\]]*)\]/.exec(got.hs);
        t.ok(m, "handshake bytes (" + got.hs + ")");
        var info = F.parseInfo(m[1].split(", ").map(function (h) { return parseInt(h, 16); }));
        t.deepEqual(info, { v: 1, mtu: 64 }, "info carries the request mtu");
    });
    t.run("one central at a time", function () {
        t.ok(has(got.foreign, "NotPermitted") && has(got.foreign, "another central"),
             "second central refused (" + got.foreign + ")");
        t.ok(has(hostOut, "ble: refused AA:BB:CC:DD:EE:02"), "logged");
    });
    var frames = [], dec = new F.Decoder(), chunks = notifications(monitorOut);
    t.run("frames over notifications", function () {
        t.ok(chunks.length > 2, "notifications seen (" + chunks.length + ")");
        chunks.forEach(function (c) {
            t.ok(c.length <= 61, "chunk within mtu - 3 (" + c.length + ")");
            var f = dec.push(c);
            if (f !== null) frames.push(JSON.parse(f));
        });
        var kinds = frames.map(function (f) { return f.t; });
        var i = kinds.indexOf("iface");
        t.ok(i >= 0, "iface after hello (" + kinds.join(",") + ")");
        t.equal(frames[i].name, "SystemInfo", "the device's type name");
        t.ok(kinds.indexOf("dump") > i, "dump follows");
    });
    t.run("call round trip, UTF-8 intact", function () {
        var ret = frames.filter(function (f) { return f.t === "ret" && f.rid === 7; })[0];
        t.ok(ret, "ret frame");
        t.equal(ret.value, "grüße:🌡️");
        t.equal(ret.error, "");
    });
    t.run("blephy control frame", function () {
        var phy = frames.filter(function (f) { return f.t === "blephy"; });
        t.equal(phy.length, 2, "two answers (" + JSON.stringify(phy) + ")");
        t.ok(phy[0] && has(phy[0].error, "not allowed"), "outside the allow-list refused");
        t.ok(phy[1] && phy[1].error, "no HCI link: an error, not silence");
        t.ok(!has(hostOut, "blephy"), "the host never saw it");
    });
    t.run("lost chunk closes the link", function () {
        t.ok(has(got.gap, "lost chunk"), "refused (" + got.gap + ")");
        t.ok(has(hostOut, "link to AA:BB:CC:DD:EE:01 closed"), "link closed");
        t.ok(has(hostOut, "▼ peer"), "peer dropped");
        t.ok(has(got["after-gap"], "NotPermitted"), "no link after it (" + got["after-gap"] + ")");
    });
    clearTimeout(guard);
    if (Sys.getenv("DEBUG_BLE")) print(hostOut, "\nhost state", host.state(), host.exitCode());
    host.kill();
    t.summary();
    exit(0);
}
