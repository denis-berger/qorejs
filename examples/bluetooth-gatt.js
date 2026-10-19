#!/usr/bin/env qorejs
// GATT walk — connect to one BLE peripheral, list its services and
// characteristics, read the first readable characteristic, and watch the
// first notifiable one for a few seconds using the raw Qt CCCD recipe
// (write 0x0100 to the Client Characteristic Configuration descriptor).
// The GATT-client half of dendrite's ble_console.py, in one file.
//
//   qorejs examples/bluetooth-gatt.js <target> [watch-ms] [service...]
//
// <target> is an address (AA:BB:CC:DD:EE:FF), an advertised service UUID
// (16-bit "fff0" or full), or else the advertised name. Phones advertise
// from a rotating random address, so match them by name or service.
// [service...] limits the walk to those services (16-bit or full UUIDs).
//
// Details are discovered one service at a time with SkipValueDiscovery:
// a full discovery reads every readable value, and a service the peer
// guards (Android's LE Audio services want pairing) stalls that read
// until BlueZ drops the whole link.
//
// Note (Qt semantics): writes with WriteWithoutResponse never emit
//   characteristicWritten; mtu() is -1 on Linux (the BlueZ D-Bus backend
//   does not expose the negotiated ATT MTU — size writes defensively).
const { QBluetoothDeviceDiscoveryAgent, Bluetooth,
        QLowEnergyService } = require("qore:bluetooth");

const want = argv[1];
const watchMs = parseInt(argv[2], 10) || 5000;
if (!want) {
    console.error("usage: bluetooth-gatt.js <address|service-uuid|name> " +
                  "[watch-ms] [service...]");
    exit(1);
}

// Qt prints UUIDs braced and lower-case; expand 16/32-bit SIG short forms.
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

// 1. Scan until the target advertises (Bluetooth.central needs a device
//    handle — the connect path keys off the discovered QBluetoothDeviceInfo).
//    deviceUpdated too: a name or service list can arrive in a later packet.
//    State is declared up here: start() emits deviceFound synchronously for
//    devices BlueZ has cached, and V4 has no TDZ (quirk #38).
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

// 3. Read the first readable characteristic (values were skipped above).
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

// 4. Watch the first notifiable characteristic of the services walked.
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
