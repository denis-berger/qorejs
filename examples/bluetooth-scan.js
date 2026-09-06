#!/usr/bin/env qorejs
// BLE observer — scan and print every nearby device, with manufacturer
// data. The dendrite beacon_scan.py equivalent: connectionless, decodes
// advertising payloads.
//
//   qorejs examples/bluetooth-scan.js [scan-ms]
const { QBluetoothDeviceDiscoveryAgent } = require("qore:bluetooth");

const ms = parseInt(argv[1], 10) || 10000;

const agent = new QBluetoothDeviceDiscoveryAgent();
const seen = {};

agent.deviceFound.connect(function (d) {
    seen[d.address || d.deviceUuid] = d;
    printDevice(d, "found ");
});
agent.deviceUpdated.connect(function (d) {
    seen[d.address || d.deviceUuid] = d;
    printDevice(d, "update");
});

function printDevice(d, tag) {
    var line = tag + "  " + (d.name || "(anon)") +
               "  " + (d.address || d.deviceUuid) +
               "  rssi " + d.rssi;
    var md = d.manufacturerData();
    for (var id in md) line += "  mfg[" + id + "]=0x" + md[id];
    console.log(line);
}

agent.finished.connect(function () {
    console.log("--- " + Object.keys(seen).length + " device(s) in " + ms + " ms");
    exit(0);
});

agent.setLowEnergyDiscoveryTimeout(ms);
agent.start(agent.LowEnergyMethod);
