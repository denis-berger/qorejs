#!/usr/bin/env qorejs
// A BLE beacon whose manufacturer data has a counter (company 0xFFFF, "qore" and a byte), over
// BlueZ's D-Bus interface, since Qt's own advertiser knows no PHY.
//
//   qorejs examples/bluetooth-beacon.js [legacy|1m|2m|coded] [seconds] [tx-dBm]
//
// Every scanner sees "legacy"; the others are extended advertising, "coded" for a long range.
// It is connectable because it changes: BlueZ gives one that is not a new address each time, and a
// phone would see a new device each second.
// To see it: examples/bluetooth-scan.js, or nRF Connect on a phone.
var LEAdvertisement = require("../lib/bluez-advertisement").LEAdvertisement;

var mode = (argv[1] || "coded").toLowerCase();
var seconds = parseInt(argv[2], 10) || 60;
var channel = { legacy: undefined, "1m": "1M", "2m": "2M", coded: "Coded" };

var counter = 0, updates = 0;
function payload() { return [0x71, 0x6f, 0x72, 0x65, counter]; }   // "qore" + n

// exit() ends the process only later.
if (!channel.hasOwnProperty(mode)) {
    console.error("usage: bluetooth-beacon.js [legacy|1m|2m|coded] [seconds] [tx-dBm]");
    exit(1);
} else {
    start();
}

function start() {
    var props = {
        Type: "peripheral",
        ManufacturerData: { 0xffff: payload() },
        MinInterval: 100,
        MaxInterval: 100
    };
    if (channel[mode]) props.SecondaryChannel = channel[mode];
    if (argv[3] !== undefined) props.TxPower = parseInt(argv[3], 10);

    var adv = new LEAdvertisement(props, {
        onRelease: function () {
            console.error("BlueZ released the advertisement (adapter off?)");
            exit(1);
        }
    });

    adv.register().then(function () {
        console.log("advertising (" + mode + ", " + seconds + " s" +
                    (props.TxPower !== undefined ? ", tx " + adv.txPower() + " dBm" : "") +
                    ") at " + adv.path);
        var tick = setInterval(function () {
            counter = (counter + 1) & 0xff;
            updates++;
            adv.update({ ManufacturerData: { 0xffff: payload() } });
        }, 1000);
        setTimeout(function () {
            clearInterval(tick);
            adv.unregister().then(function () {
                console.log("stopped after " + updates + " update(s)");
                exit(0);
            });
        }, seconds * 1000);
    }).catch(function (e) {
        console.error(String(e));
        exit(1);
    });
}
