#!/usr/bin/env qorejs
// requires: bluetooth dbus
// LEAdvertisement (Qore.Bluetooth, C++) — the beacon element. Two tiers:
//   - no radio (always runs): on the SESSION bus (no BlueZ there, so
//     RegisterAdvertisement fails with ServiceUnknown — the export stays and
//     is read back from ANOTHER process with gdbus, as BlueZ would): D-Bus
//     types of every property, typed-array / ArrayBuffer / hex / array bytes,
//     "" = absent, the refused combinations (no BlueZ call), BlueZ's TxPower
//     write-back, Release.
//   - live (QOREJS_BT_ADV=1): register coded on the system bus, coalesced
//     binding-style updates, unregister.
var t = require("../lib/test");
var bt = require("qore:bluetooth");
var dbus = require("qore:dbus");

var session = new dbus.DBusConnection("session").baseService();
// Also keeps the process alive across the Promise hops (a Promise holds no
// tracker, and nothing else is pending between two activations).
var guard = setTimeout(function () { console.error("FAIL: timeout"); exit(1); }, 20000);

function gdbus(path, method, args, cb) {
    var p = new QProcess(), out = "";
    p.setProcessChannelMode(QProcess.MergedChannels);
    p.readyRead.connect(function () { out += p.readAllStandardOutput().toString(); });
    p.finished.connect(function () { cb(out.trim()); });
    p.start("gdbus", ["call", "--session", "--timeout", "5", "--dest", session,
                      "--object-path", path, "--method", method].concat(args));
}

// [key, path, method, args] one after another; each output lands in got[key].
function runCalls(calls, done) {
    var got = {};
    (function next(i) {
        if (i === calls.length) { done(got); return; }
        gdbus(calls[i][1], calls[i][2], calls[i][3], function (out) {
            got[calls[i][0]] = out;
            next(i + 1);
        });
    })(0);
}

function has(s, needle) { return String(s).indexOf(needle) !== -1; }

// Activate on the session bus; resolve with the error message (the
// ServiceUnknown of the missing BlueZ, or a refusal).
function activate(adv) {
    return new Promise(function (resolve) {
        adv.errorOccurred.connect(function once(m) {
            adv.errorOccurred.disconnect(once);
            resolve(m);
        });
        adv.active = true;
    });
}

function make(props) {
    var a = new bt.LEAdvertisement();
    a.bus = "session";
    Object.keys(props).forEach(function (k) { a[k] = props[k]; });
    return a;
}

var full = make({
    secondaryChannel: "Coded",
    manufacturerData: { 0xffff: [0x71, 0x6f, 7], 76: "0215aa", 1: new Uint8Array([1, 2]).buffer,
                        2: new Uint8Array([3, 4]) },
    serviceData: { fff0: [9] },
    data: { 0x16: "00ff" },
    serviceUuids: ["fff0"],
    includes: ["tx-power"],
    discoverable: true,
    appearance: 0x0340,
    minInterval: 100,
    maxInterval: 200,
    txPower: -5
});
var plain = make({ secondaryChannel: "", localName: "" });   // "" = absent

activate(full).then(function (fullErr) {
    t.run("activation without BlueZ", function () {
        t.ok(has(fullErr, "RegisterAdvertisement") && has(fullErr, "ServiceUnknown"),
             "BlueZ error reported (" + fullErr + ")");
        t.equal(full.active, false, "active dropped back to false");
        t.equal(full.registered, false, "not registered");
        t.equal(full.errorString, fullErr, "errorString");
    });
    return activate(plain);
}).then(function () {
    var iface = "org.bluez.LEAdvertisement1";
    var P = "org.freedesktop.DBus.Properties.";
    runCalls([
        ["all", full.path, P + "GetAll", [iface]],
        ["get", full.path, P + "Get", [iface, "Appearance"]],
        ["getNone", full.path, P + "Get", [iface, "LocalName"]],
        ["plain", plain.path, P + "GetAll", [iface]],
        ["intro", full.path, "org.freedesktop.DBus.Introspectable.Introspect", []],
        ["setTx", full.path, P + "Set", [iface, "TxPower", "<int16 3>"]],
        ["setType", full.path, P + "Set", [iface, "Type", "<'broadcast'>"]],
        ["release", plain.path, "org.bluez.LEAdvertisement1.Release", []]
    ], function (got) {
        t.run("D-Bus types", function () {
            var all = got.all;
            t.ok(has(all, "'ManufacturerData': <{uint16 1: <[byte 0x01, 0x02]>, " +
                          "2: <[byte 0x03, 0x04]>, 65535: <[byte 0x71, 0x6f, 0x07]>, " +
                          "76: <[byte 0x02, 0x15, 0xaa]>}>"),
                 "a{qv}, ArrayBuffer / typed array / array / hex (" + all + ")");
            t.ok(has(all, "'ServiceData': <{'fff0': <[byte 0x09]>}>"), "a{sv} bytes");
            t.ok(has(all, "'Data': <{byte 0x16: <[byte 0x00, 0xff]>}>"), "a{yv}");
            t.ok(has(all, "'MinInterval': <uint32 100>") && has(all, "'MaxInterval': <uint32 200>"),
                 "u intervals");
            t.ok(has(all, "'TxPower': <int16 -5>"), "n TxPower");
            t.ok(has(all, "'Appearance': <uint16 832>"), "q Appearance");
            t.ok(has(all, "'Discoverable': <true>"), "b");
            t.ok(has(all, "'ServiceUUIDs': <['fff0']>") && has(all, "'Includes': <['tx-power']>"),
                 "as");
            t.ok(has(all, "'SecondaryChannel': <'Coded'>") && has(all, "'Type': <'peripheral'>"),
                 "s, type defaults to peripheral");
            t.ok(!has(all, "LocalName") && !has(all, "Timeout"), "unassigned properties absent");
            t.equal(got.get, "(<uint16 832>,)", "Get wraps the value");
            t.ok(has(got.getNone, "UnknownProperty"), "Get of an absent property");
            t.equal(got.plain, "({'Type': <'peripheral'>},)", "empty strings count as absent");
            t.ok(has(got.intro, "<property name=\"TxPower\" type=\"n\" access=\"readwrite\"/>") &&
                 has(got.intro, "<method name=\"Release\"/>"), "introspection");
        });
        t.run("BlueZ write-back and Release", function () {
            t.equal(got.setTx, "()", "Set TxPower answered");
            t.equal(full.txPower, 3, "txPower follows BlueZ's write-back");
            t.ok(has(got.setType, "PropertyReadOnly"), "other properties read-only");
            t.equal(got.release, "()", "Release answered");
        });
        refusals();
    });
}).catch(function (e) { console.error("FAIL: " + e); exit(1); });

var releasedSeen = 0;
plain.released.connect(function () { releasedSeen++; });

function refusals() {
    var cases = [
        ["extended + name", { secondaryChannel: "Coded", localName: "x" }, "scan response"],
        ["extended + local-name include", { secondaryChannel: "1M", includes: ["local-name"] },
         "scan response"],
        ["bad type", { type: "beacon" }, "type must be"],
        ["bad channel", { secondaryChannel: "3M" }, "secondaryChannel must be"],
        ["byte out of range", { manufacturerData: { 1: [300] } }, "0..255"],
        ["bad hex", { manufacturerData: { 1: "abc" } }, "hex string"],
        ["company id out of range", { manufacturerData: { 70000: [1] } }, "0..65535"],
        ["min > max", { minInterval: 300, maxInterval: 100 }, "exceeds"]
    ];
    var msgs = cases.map(function (c) {
        var a = make(c[1]), msg = "";
        a.errorOccurred.connect(function (m) { msg = m; });
        a.active = true;                 // refused synchronously, before any export
        return [c, msg, a.active];
    });
    t.run("refused before BlueZ is asked", function () {
        msgs.forEach(function (r) {
            t.ok(has(r[1], r[0][2]) && !has(r[1], "RegisterAdvertisement"),
                 r[0][0] + " (" + r[1] + ")");
            t.equal(r[2], false, r[0][0] + ": active back to false");
        });
        t.equal(releasedSeen, 1, "released() fired on BlueZ's Release");
        t.equal(plain.active, false, "Release leaves active false");
    });
    clearTimeout(guard);
    if (Sys.getenv("QOREJS_BT_ADV") !== "1") { t.summary(); exit(0); return; }
    live();
}

function live() {
    var a = new bt.LEAdvertisement();
    a.secondaryChannel = "Coded";
    a.manufacturerData = { 0xffff: [0x71, 0x6f, 0x72, 0x65, 0] };
    var guard = setTimeout(function () { console.error("FAIL: live tier timeout"); exit(1); }, 10000);
    var errors = [];
    a.errorOccurred.connect(function (m) { errors.push(m); });
    a.registeredChanged.connect(function () {
        if (a.registered) {
            // Two changes in one turn go out as one PropertiesChanged.
            a.manufacturerData = { 0xffff: [0x71, 0x6f, 0x72, 0x65, 1] };
            a.manufacturerData = { 0xffff: [0x71, 0x6f, 0x72, 0x65, 2] };
            setTimeout(function () { a.active = false; }, 500);
            return;
        }
        clearTimeout(guard);
        t.run("live: coded register / update / unregister", function () {
            t.equal(errors.length, 0, "no errors (" + errors.join("; ") + ")");
            t.equal(a.active, false, "inactive");
        });
        t.summary();
        exit(0);
    });
    a.active = true;
}
