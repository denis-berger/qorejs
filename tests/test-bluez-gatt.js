#!/usr/bin/env qorejs
// requires: dbus
// lib/bluez-gatt.js. Two tiers:
//   - no radio (always runs, needs a system bus): validation, then the
//     exported tree driven over D-Bus exactly as BlueZ drives it — the test
//     calls its OWN objects (GetManagedObjects, ReadValue with an offset,
//     WriteValue incl. an offset splice, StartNotify -> notify() ->
//     PropertiesChanged(Value), StopNotify, gatt.error replies).
//   - live (QOREJS_BT_GATT=1): RegisterApplication / UnregisterApplication
//     with BlueZ. A real central (phone) is a manual check:
//     examples/bluetooth-peripheral.js.

var t = require("../lib/test");
var gatt = require("../lib/bluez-gatt");
var dbus = require("qore:dbus");

var bus = new dbus.DBusConnection("system");
if (!bus.isConnected()) {
    console.log("SKIP: no system bus");
    exit(0);
} else {
    main();
}

function rejects(fn, needle, what) {
    var msg = "";
    try { fn(); } catch (e) { msg = String(e); }
    t.ok(msg.indexOf(needle) !== -1, what + " (" + (msg || "no throw") + ")");
}

function bytes(buf) { return Array.from(new Uint8Array(buf)).join(","); }

function iface(path, name) {
    return new dbus.QDBusInterface(bus.baseService(), path, name, "system");
}

function main() {
    t.run("validation", function () {
        var app = new gatt.GattApplication();
        rejects(function () { app.addService({ UUID: "xyz" }); }, "not a UUID", "bad UUID");
        rejects(function () { app.addService({ UUID: "fff0", Bogus: 1 }); },
                "unknown service option", "unknown option");
        rejects(function () { app.addService({}); }, "needs a UUID", "missing UUID");
        t.equal(gatt.fullUuid("FFF0"), "0000fff0-0000-1000-8000-00805f9b34fb", "16-bit expands");
    });

    var reads = 0, starts = 0, stops = 0, writes = [];
    var app = new gatt.GattApplication();
    var svc = app.addService({ UUID: "fff0" });
    var stored = svc.addCharacteristic({ UUID: "fff1", Flags: ["read", "write", "notify"],
                                         Value: [1, 2, 3, 4],
                                         StartNotify: function () { starts++; },
                                         StopNotify: function () { stops++; } });
    var desc = stored.addDescriptor({ UUID: "2901", Value: "héllo" });
    var custom = svc.addCharacteristic({
        UUID: "fff2", Flags: ["read", "write"],
        ReadValue: function (options) { reads++; return [9, 8, 7]; },
        WriteValue: function (value, options) {
            if (new Uint8Array(value)[0] === 0xff) return gatt.error("NotPermitted", "no ff");
            writes.push(bytes(value) + "/" + (options.type || ""));
        }
    });
    app._exportTree();

    var changed = [];
    var sub = bus.subscribe("", stored.path, "org.freedesktop.DBus.Properties",
                            "PropertiesChanged", function (args) { changed.push(args[1]); });

    t.run("object tree (GetManagedObjects)", function () {
        var r = iface(app.path, "org.freedesktop.DBus.ObjectManager").call("GetManagedObjects");
        var objs = r[0];
        var paths = Object.keys(objs).sort();
        t.equal(paths.join(" "), [svc.path, stored.path, desc.path, custom.path].sort().join(" "),
                "service, characteristics, descriptor");
        var c = objs[stored.path]["org.bluez.GattCharacteristic1"];
        t.equal(c.Service, svc.path, "characteristic Service");
        t.equal(c.Flags.join(","), "read,write,notify", "Flags");
        t.equal(objs[svc.path]["org.bluez.GattService1"].Primary, true, "Primary defaults true");
    });

    var C1 = "org.bluez.GattCharacteristic1";
    t.run("ReadValue: stored value, offset, custom handler", function () {
        var ch = iface(stored.path, C1);
        t.equal(bytes(ch.call("ReadValue", [{}], "a{sv}")[0]), "1,2,3,4", "whole value");
        t.equal(bytes(ch.call("ReadValue", [{ offset: 2 }], "a{sv}")[0]), "3,4", "offset 2");
        t.equal(ch.call("ReadValue", [{ offset: 9 }], "a{sv}"), undefined, "offset past end fails");
        t.equal(bytes(iface(custom.path, C1).call("ReadValue", [{}], "a{sv}")[0]), "9,8,7",
                "custom ReadValue");
        t.equal(reads, 1, "handler ran once");
        t.equal(bytes(iface(desc.path, "org.bluez.GattDescriptor1")
                      .call("ReadValue", [{}], "a{sv}")[0]),
                "104,195,169,108,108,111", "descriptor string Value as UTF-8");
    });

    t.run("WriteValue: replace, offset splice, custom handler, error reply", function () {
        var ch = iface(stored.path, C1);
        ch.call("WriteValue", [[5, 6], {}], "aya{sv}");
        t.equal(bytes(stored.value()), "5,6", "replaced");
        ch.call("WriteValue", [[7, 8, 9], { offset: 1 }], "aya{sv}");
        t.equal(bytes(stored.value()), "5,7,8,9", "spliced at offset 1");
        var cu = iface(custom.path, C1);
        cu.call("WriteValue", [[1], { type: "command" }], "aya{sv}");
        t.equal(writes.join(";"), "1/command", "custom WriteValue got value + options");
        t.equal(cu.call("WriteValue", [[0xff], {}], "aya{sv}"), undefined,
                "gatt.error() answers with a D-Bus error");
        t.ok(cu.lastError().indexOf("no ff") !== -1, "error text carried (" + cu.lastError() + ")");
    });

    t.run("notify only while subscribed", function () {
        t.equal(stored.notify([1]), false, "not subscribed: stored, not pushed");
        iface(stored.path, C1).call("StartNotify");
        t.ok(stored.notifying && starts === 1, "StartNotify -> notifying + handler");
        t.equal(stored.notify([42]), true, "pushed while subscribed");
        iface(stored.path, C1).call("StopNotify");
        t.ok(!stored.notifying && stops === 1, "StopNotify -> handler");
    });

    setTimeout(function () {
        sub.unsubscribe();
        t.run("PropertiesChanged reached the bus", function () {
            var values = changed.filter(function (c) { return c.Value !== undefined; });
            t.equal(values.length, 1, "one Value change (the subscribed notify)");
            t.equal(values.length && bytes(values[0].Value), "42", "carries the new value");
            t.ok(changed.some(function (c) { return c.Notifying === true; }), "Notifying true");
            t.ok(changed.some(function (c) { return c.Notifying === false; }), "Notifying false");
        });
        app.unregister().then(function () {
            if (Sys.getenv("QOREJS_BT_GATT") !== "1") { t.summary(); exit(0); return; }
            live();
        });
    }, 300);
}

function live() {
    var app = new gatt.GattApplication();
    app.addService({ UUID: "fff0" }).addCharacteristic({ UUID: "fff1", Flags: ["read"],
                                                         Value: [1] });
    var guard = setTimeout(function () { console.error("FAIL: live tier timeout"); exit(1); }, 10000);
    app.register().then(function () {
        return app.unregister();
    }).then(function () {
        clearTimeout(guard);
        t.run("live: BlueZ accepted and released the application", function () { t.ok(true); });
        t.summary();
        exit(0);
    }).catch(function (e) { console.error("FAIL: " + e); exit(1); });
}
