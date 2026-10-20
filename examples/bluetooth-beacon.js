#!/usr/bin/env qorejs
// BLE beacon — an advertisement whose manufacturer data carries a counter
// that changes every second, on the legacy 1M PHY or LE Coded (long range). Straight through BlueZ D-Bus
// (lib/bluez-advertisement.js): Qt's advertiser has no PHY and no service data.
//
//   qorejs examples/bluetooth-beacon.js [legacy|1m|2m|coded] [seconds] [tx-dBm]
//
// legacy = classic ADV_IND every scanner sees; 1m/2m/coded = extended
// advertising with that secondary PHY (coded = LE Coded on both channels).
// Connectable (Type "peripheral") on purpose: BlueZ re-adds the set on every
// update, and a non-connectable one gets a new random address each time — the
// phone would see a new device per second, the counter never moving. The
// public address keeps it one device. A static beacon can use "broadcast".
// Payload: company 0xFFFF (test id), "qore" + one counter byte.
// Watch it from a phone (nRF Connect: unnamed device, manufacturer data
// 0xFFFF; the details show the PHYs) or from qorejs examples/bluetooth-scan.js.
var LEAdvertisement = require("../lib/bluez-advertisement").LEAdvertisement;

var mode = (argv[1] || "coded").toLowerCase();
var seconds = parseInt(argv[2], 10) || 60;
var channel = { legacy: undefined, "1m": "1M", "2m": "2M", coded: "Coded" };

var counter = 0, updates = 0;
function payload() { return [0x71, 0x6f, 0x72, 0x65, counter]; }   // "qore" + n

// exit() is deferred (quirk #7): a bad mode must not fall through to register.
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
