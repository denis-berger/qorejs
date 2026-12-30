#!/usr/bin/env qorejs
// Connects to a BLE device, lists its services and characteristics, reads the first one that
// can be read and watches the first one that notifies.
//
//   qorejs examples/bluetooth-gatt.js <target> [watch-ms] [service...]
//
// <target> is an address (AA:BB:CC:DD:EE:FF), a service UUID ("fff0" or all of it) or a name.
// A phone changes its address: take the name or a service. [service...] limits what is listed.
//
// One service at a time and with SkipValueDiscovery: otherwise Qt reads every value, and one
// that wants pairing, as on Android, stalls until BlueZ ends the connection.
//
// With Qt on Linux, mtu() is -1, and a write without response never emits characteristicWritten.
const { QBluetoothDeviceDiscoveryAgent, Bluetooth,
        QLowEnergyService } = require("qore:bluetooth");

const want = argv[1];
const watchMs = parseInt(argv[2], 10) || 5000;
if (!want) {
    console.error("usage: bluetooth-gatt.js <address|service-uuid|name> " +
                  "[watch-ms] [service...]");
    exit(1);
}

// Qt writes them in braces and lower case, in full.
function fullUuid(s) {
    s = s.toLowerCase().replace(/[{}]/g, "");
    if (/^[0-9a-f]{4}$/.test(s)) s = "0000" + s;
    if (/^[0-9a-f]{8}$/.test(s)) s += "-0000-1000-8000-00805f9b34fb";
    return "{" + s + "}";
}
function isUuid(s) {
    return /^\{?([0-9a-f]{4}|[0-9a-f]{8}|[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12})\}?$/i.test(s);
}

const isAddr = /^([0-9a-f]{2}:){5}[0-9a-f]{2}$/i.test(want);
const wantSvc = !isAddr && isUuid(want) ? fullUuid(want) : null;
const only = argv.slice(3).map(fullUuid);

function matches(d) {
    if (isAddr) return d.address.toUpperCase() === want.toUpperCase();
    if (wantSvc) return Array.from(d.serviceUuids()).indexOf(wantSvc) >= 0;
    return d.name === want;
}

// 1. Scan for it: to connect takes the QBluetoothDeviceInfo. A name or service may come in a later
//    packet (deviceUpdated). The variables are declared first, since start() emits deviceFound at
//    once for devices BlueZ knows.
const agent = new QBluetoothDeviceDiscoveryAgent();
let target = null;
let leaving = false;
function consider(d) {
    if (target || !matches(d)) return;
    target = d;
    agent.stop();
    connect();
}
agent.deviceFound.connect(consider);
agent.deviceUpdated.connect(consider);
agent.finished.connect(function () {
    if (target) return;
    console.error(want + " not seen in 15 s of scanning");
    exit(1);
});
agent.setLowEnergyDiscoveryTimeout(15000);
if (want) agent.start(agent.LowEnergyMethod);  // exit() above is deferred

// 2. Connect and walk.
function connect() {
    console.log("connecting to " + target.address + " (" +
                (target.name || "anon") + ")");
    const ctrl = Bluetooth.central(target);

    ctrl.errorOccurred.connect(function (err) {
        console.error("controller error " + err + ": " + ctrl.errorString);
        exit(1);
    });
    ctrl.disconnected.connect(function () {
        if (leaving) {
            console.log("disconnected");
            exit(0);
            return;
        }
        console.error("peer dropped the link");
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
    const all = Array.from(ctrl.services());
    const uuids = only.length
        ? all.filter(function (u) { return only.indexOf(u) >= 0; })
        : all;
    console.log(all.length + " service(s)" +
                (only.length ? ", walking " + uuids.length : ""));
    const walked = [];

    function next(i) {
        if (i >= uuids.length) return readFirst(ctrl, walked);
        const u = uuids[i];
        const svc = ctrl.createServiceObject(u);
        if (!svc) return next(i + 1);

        let settled = false;
        function settle() {
            if (settled) return;
            settled = true;
            next(i + 1);
        }
        svc.stateChanged.connect(function (s) {
            if (s !== QLowEnergyService.RemoteServiceDiscovered) return;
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
            walked.push(svc);
            settle();
        });
        svc.errorOccurred.connect(function (e) {
            console.log("  service " + u + " error " + e + " (skipped)");
            settle();
        });
        svc.discoverDetails(QLowEnergyService.SkipValueDiscovery);
    }
    if (uuids.length === 0) return disconnect(ctrl);
    next(0);
}

// 3. Read (the values were skipped above).
function readFirst(ctrl, walked) {
    for (let i = 0; i < walked.length; i++) {
        const svc = walked[i];
        const chars = svc.characteristics();
        for (let j = 0; j < chars.length; j++) {
            const c = chars[j];
            if (!c.readable) continue;
            svc.characteristicRead.connect(function (ch, v) {
                if (ch !== c) return;
                const bytes = Array.from(new Uint8Array(v)).map(function (b) {
                    return (b < 16 ? "0" : "") + b.toString(16);
                }).join("");
                console.log("read " + c.uuid + " = " + bytes);
                watchFirstNotifiable(ctrl, walked);
            });
            svc.readCharacteristic(c);
            return;
        }
    }
    watchFirstNotifiable(ctrl, walked);
}

// 4. Watch: 0x0100 in its Client Characteristic Configuration switches notifications on.
function watchFirstNotifiable(ctrl, walked) {
    for (let i = 0; i < walked.length; i++) {
        const svc = walked[i];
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
    leaving = true;
    ctrl.disconnectFromDevice();
    setTimeout(function () {
        console.error("no disconnect within 5 s");
        exit(1);
    }, 5000);
}
