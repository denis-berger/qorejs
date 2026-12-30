#!/usr/bin/env qorejs
// A BLE device with a service fff0, over BlueZ's D-Bus interface. No root:
//
//   fff1  read, notify   a counter, once a second while somebody listens; takes what is
//                        written to fff2
//   fff2  write          logged, and copied to fff1
//   fff3  read (secure)  only with "secure", after pairing with a passkey that this prints
//
//   qorejs examples/bluetooth-peripheral.js [seconds] [secure]
//
// Both sides keep the pairing: forget it on the phone and with bluetoothctl remove <address>.
//
// On a phone: nRF Connect, Scanner, "qorejs", Connect.
var gatt = require("../lib/bluez-gatt");
var LEAdvertisement = require("../lib/bluez-advertisement").LEAdvertisement;
var bluezAgent = require("../lib/bluez-agent");

var args = argv.slice(1);
var secure = args.indexOf("secure") !== -1;
var seconds = parseInt(args.filter(function (a) { return a !== "secure"; })[0], 10) || 300;
var counter = 0, tick = null, agent = null;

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

if (secure) {
    svc.addCharacteristic({
        UUID: "fff3",
        Flags: ["encrypt-authenticated-read"],
        ReadValue: function (options) {
            console.log("secure read of fff3 by " + (options.device || "?"));
            return "bonded";
        }
    });
    // This side shows the passkey, the phone types it.
    agent = new bluezAgent.Agent({
        Capability: "DisplayOnly",
        DisplayPasskey: function (device, passkey, entered) {
            if (entered === 0)
                console.log("PAIRING " + bluezAgent.addressOf(device) + ": enter passkey " +
                            ("00000" + passkey).slice(-6) + " on the phone");
        },
        RequestAuthorization: function (device) { return true; },
        AuthorizeService: function (device, uuid) { return true; },
        Cancel: function () { console.log("pairing canceled"); }
    });
}

app.onConnection = function (address, connected) {
    console.log((connected ? "connected: " : "disconnected: ") + address);
};

// Without a SecondaryChannel there is room for the name.
var adv = new LEAdvertisement({
    Type: "peripheral",
    ServiceUUIDs: ["fff0"],
    LocalName: "qorejs",
    Discoverable: true
});

function stop(code) {
    if (tick) clearInterval(tick);
    adv.unregister().then(function () { return app.unregister(); })
        .then(function () { return agent && agent.unregister(); })
        .then(function () { exit(code); }, function () { exit(code); });
}

(agent ? agent.register({ default: true }) : Promise.resolve()).then(function () {
    return app.register();
}).then(function () {
    return adv.register();
}).then(function () {
    console.log("serving fff0 as \"qorejs\" for " + seconds + " s" +
                (secure ? " (fff3 needs pairing)" : ""));
    setTimeout(function () { stop(0); }, seconds * 1000);
    onSignal("SIGINT", function () { stop(0); });
}).catch(function (e) {
    console.error(String(e));
    stop(1);
});
