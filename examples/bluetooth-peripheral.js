#!/usr/bin/env qorejs
// BLE peripheral (GATT server) — a connectable "qorejs" advertisement and a
// service fff0 with two characteristics, straight through BlueZ D-Bus
// (lib/bluez-gatt.js + lib/bluez-advertisement.js; no root):
//
//   fff1  read, notify   a counter; ticks once a second while a central is
//                        subscribed, and takes the value of every fff2 write
//   fff2  write          logged, then echoed into fff1
//
//   qorejs examples/bluetooth-peripheral.js [seconds]      (Ctrl-C stops early)
//
// From a phone: nRF Connect -> Scanner -> "qorejs" -> Connect; read fff1,
// tap the notify arrows, write to fff2. Unlike Qt's peripheral role, every
// event reaches the script: connect/disconnect, subscribe/unsubscribe, reads,
// writes.
var gatt = require("../lib/bluez-gatt");
var LEAdvertisement = require("../lib/bluez-advertisement").LEAdvertisement;

var seconds = parseInt(argv[1], 10) || 300;
var counter = 0, tick = null;

var app = new gatt.GattApplication();
var svc = app.addService({ UUID: "fff0" });
var counterChar = svc.addCharacteristic({
    UUID: "fff1",
    Flags: ["read", "notify"],
    Value: [counter],
    ReadValue: function (options) {
        console.log("read fff1 by " + (options.device || "?") + " -> " + counter);
        return [counter];
    },
    StartNotify: function () {
        console.log("central subscribed to fff1");
        tick = setInterval(function () {
            counter = (counter + 1) & 0xff;
            counterChar.notify([counter]);
        }, 1000);
    },
    StopNotify: function () {
        console.log("central unsubscribed from fff1");
        clearInterval(tick);
        tick = null;
    }
});
counterChar.addDescriptor({ UUID: "2901", Flags: ["read"], Value: "qorejs counter" });

svc.addCharacteristic({
    UUID: "fff2",
    Flags: ["write", "write-without-response"],
    WriteValue: function (value, options) {
        var bytes = Array.from(new Uint8Array(value));
        console.log("write fff2 (" + (options.type || "request") + "): " +
                    bytes.map(function (b) { return (b < 16 ? "0" : "") + b.toString(16); }).join(" "));
        if (bytes.length) {
            counter = bytes[0];
            counterChar.notify([counter]);
        }
    }
});

app.onConnection = function (address, connected) {
    console.log((connected ? "connected: " : "disconnected: ") + address);
};

// Legacy advertising (no SecondaryChannel), so the name may ride along.
var adv = new LEAdvertisement({
    Type: "peripheral",
    ServiceUUIDs: ["fff0"],
    LocalName: "qorejs",
    Discoverable: true
});

function stop(code) {
    if (tick) clearInterval(tick);
    adv.unregister().then(function () { return app.unregister(); })
        .then(function () { exit(code); }, function () { exit(code); });
}

app.register().then(function () {
    return adv.register();
}).then(function () {
    console.log("serving fff0 as \"qorejs\" for " + seconds + " s");
    setTimeout(function () { stop(0); }, seconds * 1000);
    onSignal("SIGINT", function () { stop(0); });
}).catch(function (e) {
    console.error(String(e));
    stop(1);
});
