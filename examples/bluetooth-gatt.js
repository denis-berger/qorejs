#!/usr/bin/env qorejs
// GATT walk — connect to one BLE peripheral, list its services and
// characteristics, read a readable characteristic, and watch a notifiable
// one for a few seconds using the raw Qt CCCD recipe (write 0x0100 to the
// Client Characteristic Configuration descriptor). The GATT-client half of
// dendrite's ble_console.py, in one file.
//
//   qorejs examples/bluetooth-gatt.js <address> [watch-ms]
//
// Note (Qt semantics): writes with WriteWithoutResponse never emit
//   characteristicWritten; mtu() is -1 on Linux (the BlueZ D-Bus backend
//   does not expose the negotiated ATT MTU — size writes defensively).
const { QBluetoothDeviceDiscoveryAgent, Bluetooth,
        QLowEnergyService } = require("qore:bluetooth");

const addr = argv[1];
const watchMs = parseInt(argv[2], 10) || 5000;
if (!addr) {
    console.error("usage: bluetooth-gatt.js <address> [watch-ms]");
    exit(1);
}

// 1. Scan until the target advertises (Bluetooth.central needs a device
//    handle — the connect path keys off the discovered QBluetoothDeviceInfo).
const agent = new QBluetoothDeviceDiscoveryAgent();
let target = null;
agent.deviceFound.connect(function (d) {
    if (d.address === addr) target = d;
});
agent.setLowEnergyDiscoveryTimeout(15000);
agent.start(agent.LowEnergyMethod);

var deadline = setTimeout(function () {
    console.error(addr + " not seen in 15 s of scanning");
    exit(1);
}, 15500);

function poll() {
    setTimeout(function () {
        if (target) {
            clearTimeout(deadline);
            agent.stop();
            connect();
        } else {
            poll();
        }
    }, 200);
}
poll();

// 2. Connect and walk.
function connect() {
    console.log("connecting to " + addr + " (" + (target.name || "anon") + ")");
    const ctrl = Bluetooth.central(target);

    ctrl.errorOccurred.connect(function (err) {
        console.error("controller error " + err + ": " + ctrl.errorString);
        exit(1);
    });
    ctrl.discoveryFinished.connect(function () { walkServices(ctrl); });
    ctrl.connected.connect(function () {
        console.log("connected; discovering services");
        ctrl.discoverServices();
    });
    ctrl.connectToDevice();
}

function walkServices(ctrl) {
    const uuids = ctrl.services();
    console.log(uuids.length + " service(s)");
    let walked = 0;

    if (uuids.length === 0) return disconnect(ctrl);

    uuids.forEach(function (u) {
        const svc = ctrl.createServiceObject(u);
        if (!svc) return done();

        svc.stateChanged.connect(function (s) {
            if (s !== QLowEnergyService.RemoteServiceDiscovered)
                return;
            console.log("  service " + u);
            svc.characteristics().forEach(function (c) {
                const props = [];
                if (c.readable)       props.push("read");
                if (c.writable)       props.push("write");
                if (c.writeNoResponse)props.push("write-nr");
                if (c.notifiable)     props.push("notify");
                if (c.indicating)     props.push("indicate");
                console.log("    char " + c.uuid + "  [" + props.join(",") + "]");
            });
            done();
        });
        svc.errorOccurred.connect(function (e) {
            console.log("  service " + u + " error " + e);
            done();
        });
        svc.discoverDetails();
    });

    function done() {
        if (++walked === uuids.length) watchFirstNotifiable(ctrl);
    }
}

// 3. Watch the first notifiable characteristic of the service that has one.
function watchFirstNotifiable(ctrl) {
    const uuids = ctrl.services();
    for (let i = 0; i < uuids.length; i++) {
        const svc = ctrl.createServiceObject(uuids[i]); // cached handle
        const chars = svc.characteristics();
        for (let j = 0; j < chars.length; j++) {
            const c = chars[j];
            if (!c.notifiable || !c.cccd()) continue;

            console.log("watching " + c.uuid + " for " + watchMs + " ms " +
                        "(CCCD 0x0100)");
            let n = 0;
            svc.characteristicChanged.connect(function (ch, v) {
                if (ch !== c) return;
                n++;
                console.log("  notify #" + n + " (" + v.byteLength + " bytes)");
            });
            svc.writeDescriptor(c.cccd(), "\x01\x00");
            setTimeout(function () { disconnect(ctrl); }, watchMs);
            return;
        }
    }
    disconnect(ctrl); // nothing notifiable
}

function disconnect(ctrl) {
    ctrl.disconnected.connect(function () {
        console.log("disconnected");
        exit(0);
    });
    ctrl.disconnectFromDevice();
    setTimeout(function () {
        console.error("no disconnect within 5 s");
        exit(1);
    }, 5000);
}
