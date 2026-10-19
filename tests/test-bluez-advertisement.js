#!/usr/bin/env qorejs
// requires: dbus
// lib/bluez-advertisement.js. Two tiers:
//   - no radio (always runs): property validation, the extended+name refusal,
//     byte normalization, update() rules. Constructing exports an object on
//     the SYSTEM bus (no BlueZ call yet); skipped when there is none.
//   - live (QOREJS_BT_ADV=1): register / update / unregister against BlueZ
//     for legacy, 1M, 2M and LE Coded — the controller accepting the set.
//     Reception was verified by a phone (nRF Connect shows LE Coded); this
//     tier asserts BlueZ's side only.

var t = require("../lib/test");
var LEAdvertisement = require("../lib/bluez-advertisement").LEAdvertisement;
var dbus = require("qore:dbus");

if (!new dbus.DBusConnection("system").isConnected()) {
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

function main() {
    t.run("validation", function () {
        rejects(function () { new LEAdvertisement({ Type: "broadcast", Bogus: 1 }); },
                "unknown property", "unknown BlueZ property refused");
        rejects(function () { new LEAdvertisement({ Type: "beacon" }); },
                "Type must be", "bad Type refused");
        rejects(function () {
            new LEAdvertisement({ Type: "broadcast", SecondaryChannel: "Coded",
                                  LocalName: "x" });
        }, "scannable", "extended + LocalName refused");
        rejects(function () {
            new LEAdvertisement({ Type: "broadcast", SecondaryChannel: "1M",
                                  Includes: ["local-name"] });
        }, "scannable", "extended + local-name include refused");
        rejects(function () {
            new LEAdvertisement({ Type: "broadcast", ManufacturerData: { 0xffff: "ab" } });
        }, "ArrayBuffer", "string bytes refused");
    });

    t.run("construct, update rules, release the export", function () {
        var adv = new LEAdvertisement({
            Type: "broadcast",
            LocalName: "qorejs",                 // fine on legacy advertising
            ManufacturerData: { 0xffff: new Uint8Array([1, 2]) },
            ServiceData: { "fef3": [3] }
        });
        t.ok(/^\/io\/qorejs\/advertisement\d+$/.test(adv.path), "object path " + adv.path);
        t.ok(adv._values.ManufacturerData["65535"] instanceof ArrayBuffer,
             "typed array normalized to ArrayBuffer");
        t.ok(adv._values.ServiceData.fef3 instanceof ArrayBuffer,
             "byte array normalized to ArrayBuffer");
        adv.update({ ManufacturerData: { 0xffff: [9] } });
        t.equal(new Uint8Array(adv._values.ManufacturerData["65535"])[0], 9, "update applied");
        rejects(function () { adv.update({ TxPower: 3 }); }, "fixed",
                "update of a property not set at construction refused");
        adv.unregister();     // not registered with BlueZ: just drops the export
        t.ok(!adv._obj.isRegistered(), "export released");
    });

    if (Sys.getenv("QOREJS_BT_ADV") !== "1") {
        t.summary();
        exit(0);
        return;
    }
    live(["legacy", "1M", "2M", "Coded"]);
}

function live(modes) {
    if (modes.length === 0) {
        t.summary();
        exit(0);
        return;
    }
    var mode = modes[0];
    var props = { Type: "broadcast", ManufacturerData: { 0xffff: [0x71, 0] },
                  MinInterval: 100, MaxInterval: 100, TxPower: 0 };
    if (mode !== "legacy") props.SecondaryChannel = mode;
    var adv = new LEAdvertisement(props);
    var guard = setTimeout(function () {
        console.error("FAIL: " + mode + " did not finish in 10 s");
        exit(1);
    }, 10000);
    adv.register().then(function () {
        adv.update({ ManufacturerData: { 0xffff: [0x71, 1] } });
        return adv.unregister();
    }).then(function () {
        clearTimeout(guard);
        t.run("live " + mode, function () {
            t.ok(true, "registered, updated, unregistered");
            t.ok(typeof adv.txPower() === "number", "txPower " + adv.txPower());
        });
        // Re-registering right after update()+unregister() races BlueZ's
        // in-flight refresh (kernel "Failed (0x03)"); a short gap avoids it.
        setTimeout(function () { live(modes.slice(1)); }, 300);
    }).catch(function (e) {
        console.error("FAIL: " + mode + ": " + e);
        exit(1);
    });
}
