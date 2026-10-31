#!/usr/bin/env qorejs
// requires: bluetooth dbus
// GattServer / GattService / GattCharacteristic / GattDescriptor (Qore.Bluetooth,
// C++). Two tiers:
//   - no radio (always runs): a QML-declared tree (fixtures/gatt-server.qml)
//     and a JS-built one on the SESSION bus (no BlueZ there, so
//     RegisterApplication fails — the export stays) driven from ANOTHER
//     process with gdbus the way BlueZ would: GetManagedObjects, reads with
//     offsets, deferred / sync / rejected answers, stored and spliced writes,
//     notifications (gdbus monitor), faked Device1 connect signals.
//   - live (QOREJS_BT_GATT=1): register with the real BlueZ, unregister.
var t = require("../lib/test");
var bt = require("qore:bluetooth");
var dbus = require("qore:dbus");

var session = new dbus.DBusConnection("session").baseService();
// Also keeps the process alive across the Promise hops.
var guard = setTimeout(function () { console.error("FAIL: timeout"); exit(1); }, 30000);

function run(argv, cb) {
    var p = new QProcess(), out = "";
    p.setProcessChannelMode(QProcess.MergedChannels);
    p.readyRead.connect(function () { out += p.readAllStandardOutput().toString(); });
    p.finished.connect(function () { cb(out.trim()); });
    p.start(argv[0], argv.slice(1));
    return p;
}

function call(path, method, args) {
    return ["gdbus", "call", "--session", "--timeout", "5", "--dest", session,
            "--object-path", path, "--method", method].concat(args || []);
}

function emitSignal(path, signal, args) {
    return ["gdbus", "emit", "--session", "--object-path", path, "--signal", signal].concat(args);
}

// [key, argv] one after another; each output lands in got[key]. A function
// entry runs in between (state changes from this side).
function sequence(steps, done) {
    var got = {};
    (function next(i) {
        if (i === steps.length) { done(got); return; }
        if (typeof steps[i] === "function") { steps[i](); setTimeout(function () { next(i + 1); }, 50); return; }
        run(steps[i][1], function (out) { got[steps[i][0]] = out; next(i + 1); });
    })(0);
}

function has(s, needle) { return String(s).indexOf(needle) !== -1; }

function activate(obj) {
    return new Promise(function (resolve) {
        obj.errorOccurred.connect(function once(m) {
            obj.errorOccurred.disconnect(once);
            resolve(m);
        });
        obj.active = true;
    });
}

var comp = Qt.createComponent("file://" + __dirname + "/fixtures/gatt-server.qml");
if (comp.status !== 1) { console.error("FAIL: fixture: " + comp.errorString()); exit(1); }
var server = comp.createObject(null);
var P = server.path;
var C = "org.bluez.GattCharacteristic1.";
var DEV = "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF";
var monitor = null, monitorOut = null;

activate(server).then(function (err) {
    t.run("activation without BlueZ", function () {
        t.ok(has(err, "RegisterApplication") && has(err, "ServiceUnknown"), "BlueZ error (" + err + ")");
        t.equal(server.active, false, "active dropped");
    });
    sequence([
        ["tree", call(P, "org.freedesktop.DBus.ObjectManager.GetManagedObjects")],
        ["read", call(P + "/service0/char0", C + "ReadValue", ["{'offset': <uint16 2>}"])],
        ["write", call(P + "/service0/char0", C + "WriteValue",
                       ["[byte 0x41, 0x42]", "{'offset': <uint16 1>, 'type': <'request'>, " +
                        "'device': <objectpath '" + DEV + "'>}"])],
        ["readBack", call(P + "/service0/char0", C + "ReadValue", ["{}"])],
        ["badOffset", call(P + "/service0/char0", C + "ReadValue", ["{'offset': <uint16 9>}"])],
        ["desc", call(P + "/service0/char0/desc0", "org.bluez.GattDescriptor1.ReadValue", ["{}"])],
        ["deferred", call(P + "/service0/char1", C + "ReadValue", ["{'offset': <uint16 1>}"])],
        ["sync", call(P + "/service0/char2", C + "ReadValue", ["{}"])],
        ["rejected", call(P + "/service0/char2", C + "WriteValue", ["[byte 0x01]", "{}"])],
        ["getAll", call(P + "/service0/char0", "org.freedesktop.DBus.Properties.GetAll",
                        ["org.bluez.GattCharacteristic1"])],
        ["unknown", call(P + "/service9", "org.freedesktop.DBus.Properties.GetAll", ["x"])],
        function () {
            monitor = run(["gdbus", "monitor", "--session", "--dest", session],
                          function (out) { monitorOut = out; });
        },
        function () {},
        ["start", call(P + "/service0/char0", C + "StartNotify")],
        function () { server.counter.value = [9, 9]; },
        function () { server.counter.notify(); },
        ["stop", call(P + "/service0/char0", C + "StopNotify")],
        function () { server.counter.value = [7]; },
        ["connect", emitSignal(DEV, "org.freedesktop.DBus.Properties.PropertiesChanged",
                               ["'org.bluez.Device1'", "{'Connected': <true>}", "@as []"])],
        ["added", emitSignal("/", "org.freedesktop.DBus.ObjectManager.InterfacesAdded",
                             ["objectpath '/org/bluez/hci0/dev_11_22_33_44_55_66'",
                              "{'org.bluez.Device1': {'Connected': <true>}}"])],
        ["other", emitSignal("/org/bluez/hci1/dev_99_99_99_99_99_99",
                             "org.freedesktop.DBus.Properties.PropertiesChanged",
                             ["'org.bluez.Device1'", "{'Connected': <true>}", "@as []"])],
        ["disconnect", emitSignal(DEV, "org.freedesktop.DBus.Properties.PropertiesChanged",
                                  ["'org.bluez.Device1'", "{'Connected': <false>}", "@as []"])],
        function () {}
    ], function (got) {
        monitor.kill();
        setTimeout(function () { check(got); }, 100);
    });
}).catch(function (e) { console.error("FAIL: " + e); exit(1); });

function check(got) {
    t.run("tree (GetManagedObjects)", function () {
        var tree = got.tree;
        t.ok(has(tree, "'" + P + "/service0': {'org.bluez.GattService1': {'Primary': <true>, " +
                       "'UUID': <'0000fff0-0000-1000-8000-00805f9b34fb'>}}"), "service (" + tree + ")");
        t.ok(has(tree, "'" + P + "/service1': {'org.bluez.GattService1': {'Primary': <false>"),
             "secondary service");
        t.ok(has(tree, "'Flags': <['read', 'write', 'notify']>") &&
             has(tree, "'Service': <objectpath '" + P + "/service0'>"), "characteristic");
        t.ok(has(tree, "'Characteristic': <objectpath '" + P + "/service0/char0'>") &&
             has(tree, "'UUID': <'00002901-0000-1000-8000-00805f9b34fb'>"), "descriptor");
        t.ok(has(tree, "'UUID': <'0000fff3-0000-1000-8000-00805f9b34fb'>"), "full uuid kept");
    });
    t.run("reads and writes", function () {
        t.equal(got.read, "([byte 0x6c, 0x6c, 0x6f],)", "stored value from the offset");
        t.equal(got.write, "()", "write accepted");
        t.equal(server.writes.join("|"), "1 65,66 request AA:BB:CC:DD:EE:FF",
                "writeRequested: offset, bytes, type, address");
        t.equal(got.readBack, "([byte 0x68, 0x41, 0x42, 0x6c, 0x6f],)", "write spliced at the offset");
        t.ok(has(got.badOffset, "org.bluez.Error.InvalidOffset"), "offset beyond the value");
        t.equal(got.desc, "([byte 0x61, 0x20, 0x63, 0x6f, 0x75, 0x6e, 0x74, 0x65, 0x72],)",
                "descriptor string value (UTF-8)");
        t.equal(got.deferred, "([byte 0x02, 0x03, 0x04],)", "deferred answer, offset applied");
        t.equal(got.sync, "([byte 0x73, 0x79, 0x6e, 0x63],)", "resolve() in the handler");
        t.ok(has(got.rejected, "org.bluez.Error.NotPermitted") && has(got.rejected, "read-only today"),
             "reject(name, message) (" + got.rejected + ")");
        t.ok(has(got.getAll, "'Notifying': <false>") && has(got.getAll, "'Value': <[byte 0x68"),
             "Properties.GetAll");
        t.ok(has(got.unknown, "UnknownObject"), "unknown path");
    });
    t.run("notifications", function () {
        t.equal(got.start, "()", "StartNotify answered");
        t.equal(got.stop, "()", "StopNotify answered");
        t.equal(server.counter.notifying, false, "notifying back to false");
        var m = String(monitorOut);
        var pushes = m.split("'Value': <[byte 0x09, 0x09]>").length - 1;
        t.equal(pushes, 2, "value change + notify() pushed while subscribed");
        t.ok(has(m, "'Notifying': <true>") && has(m, "'Notifying': <false>"), "Notifying changes");
        t.ok(!has(m, "[byte 0x07]"), "nothing pushed after StopNotify");
    });
    t.run("connections", function () {
        t.equal(server.events.join(" "),
                "AA:BB:CC:DD:EE:FF=true 11:22:33:44:55:66=true AA:BB:CC:DD:EE:FF=false",
                "PropertiesChanged + InterfacesAdded on hci0 only");
        t.equal(server.connections.join(","), "11:22:33:44:55:66", "connections list");
    });
    jsDoor();
}

// The JS door: the same types built with new + add*().
function jsDoor() {
    var s = new bt.GattServer();
    s.bus = "session";
    var svc = new bt.GattService();
    svc.uuid = "abcd";
    var ch = new bt.GattCharacteristic();
    ch.uuid = "abce";
    ch.value = new Uint8Array([5, 6]);
    var d = new bt.GattDescriptor();
    d.uuid = "2901";
    ch.addDescriptor(d);
    svc.addCharacteristic(ch);
    s.addService(svc);
    // svc / ch are JS-owned and only the tree points at them now: the server
    // must keep them (it parents them) — a collected service crashed the next
    // introspection.
    svc = null;
    ch = null;
    gc();
    var bad = new bt.GattServer();
    bad.bus = "session";
    var badSvc = new bt.GattService();
    badSvc.uuid = "not-a-uuid";
    bad.addService(badSvc);
    var refused = [];
    [new bt.GattServer(), bad].forEach(function (x) {
        x.bus = "session";
        x.errorOccurred.connect(function (m) { refused.push(m); });
        x.active = true;
    });
    activate(s).then(function () {
        run(call(s.path + "/service0/char0", C + "ReadValue", ["{}"]), function (out) {
            t.run("JS door", function () {
                t.equal(out, "([byte 0x05, 0x06],)", "typed-array value served");
                t.equal(d.path, s.path + "/service0/char0/desc0", "paths assigned");
                t.ok(has(refused[0], "no services"), "empty server refused (" + refused[0] + ")");
                t.ok(has(refused[1], "not a UUID"), "bad uuid refused (" + refused[1] + ")");
            });
            clearTimeout(guard);
            if (Sys.getenv("QOREJS_BT_GATT") !== "1") { t.summary(); exit(0); return; }
            live();
        });
    });
}

function live() {
    var s = comp.createObject(null, { bus: "system" });
    var timer = setTimeout(function () { console.error("FAIL: live tier timeout"); exit(1); }, 10000);
    var errors = [];
    s.errorOccurred.connect(function (m) { errors.push(m); });
    s.registeredChanged.connect(function () {
        if (s.registered) { s.active = false; return; }
        clearTimeout(timer);
        t.run("live: BlueZ accepted and dropped the application", function () {
            t.equal(errors.length, 0, "no errors (" + errors.join("; ") + ")");
        });
        t.summary();
        exit(0);
    });
    s.active = true;
}
