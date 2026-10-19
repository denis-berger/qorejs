#!/usr/bin/env qorejs
// requires: bluetooth
// Qore.Bluetooth unit test. Two tiers:
//   - hardware-free (always runs): namespace shape, enum pins, error paths
//   - live radio (env-gated): QOREJS_BT_SCAN=1 -> 5 s scan asserts
//     discoveryFinished (NOT device count — a quiet room must not flake);
//     QOREJS_BT_ADDR=XX:XX:XX:XX:XX:XX -> full GATT walk against a real
//     peripheral (connect, services, details, read, CCCD notify, disconnect);
//     QOREJS_BT_NRF=<name|advertised-service-uuid> -> nRF Connect's sample
//     GATT server on a phone: read / write / read-back of User Data First
//     Name (181c/2a8a, original value restored), Heart Rate notify
//     (180d/2a37). Phones advertise from a rotating random address, hence
//     the match by name or by a service put in nRF Connect's Advertiser.
// tests/helpers/bt-peripheral.py is a PyQt6 peripheral peer — but it cannot
// be the peer of this tier on the SAME machine (BlueZ will not connect an
// adapter to itself); it serves a central on another host or a phone.

var t = require("../lib/test");

var bt = require("qore:bluetooth");
var { QBluetoothDeviceDiscoveryAgent, Bluetooth,
      QLowEnergyController, QLowEnergyService } = bt;

// ── hardware-free: namespace + enums ───────────────────────────────────────
t.run("namespace shape", function () {
    t.equal(typeof QBluetoothDeviceDiscoveryAgent, "function", "agent ctor");
    t.equal(typeof Bluetooth, "object",                  "Bluetooth factory");
    t.equal(typeof Bluetooth.central, "function",        "Bluetooth.central");
    // newQMetaObject wrappers are callable constructors -> "function"
    t.equal(typeof QLowEnergyController, "function",     "controller metaobject");
    t.equal(typeof QLowEnergyService, "function",        "service metaobject");
});

t.run("enum pins", function () {
    // Enum values land FLAT on the metaobject wrapper (quirk #1 shape) —
    // Agent.UnknownError, not Agent.Error.UnknownError.
    // Agent enums inherit through the subclass wrapper; the composed GATT
    // classes carry mirrors.
    t.equal(QBluetoothDeviceDiscoveryAgent.UnknownError, 100,
            "agent UnknownError === 100 (inherited)");
    t.equal(QBluetoothDeviceDiscoveryAgent.NoError, 0, "agent NoError === 0");
    t.equal(QBluetoothDeviceDiscoveryAgent.LowEnergyMethod, 2,
            "agent LowEnergyMethod === 0x2 (Q_FLAG registers the enum too)");
    t.equal(QBluetoothDeviceDiscoveryAgent.ClassicMethod, 1, "ClassicMethod === 0x1");
    t.equal(QLowEnergyController.DiscoveredState, 4, "controller DiscoveredState === 4");
    t.equal(QLowEnergyController.RssiReadError, 10, "controller RssiReadError === 10");
    t.equal(QLowEnergyService.WriteWithoutResponse, 1, "service WriteWithoutResponse === 1");
    t.equal(QLowEnergyService.CharacteristicReadError, 5,
            "service CharacteristicReadError === 5 (non-sequential tail)");
    t.equal(QLowEnergyService.RemoteServiceDiscovered, 3, "RemoteServiceDiscovered === 3");
    t.equal(QLowEnergyService.FullDiscovery, 0, "FullDiscovery === 0");
    t.equal(QLowEnergyService.SkipValueDiscovery, 1, "SkipValueDiscovery === 1");
});

// ── hardware-free: agent surface ───────────────────────────────────────────
t.run("agent construction + pure surface", function () {
    var agent = new QBluetoothDeviceDiscoveryAgent();
    t.equal(agent.isActive(), false, "not active on construction");
    agent.setLowEnergyDiscoveryTimeout(1234);
    t.equal(agent.lowEnergyDiscoveryTimeout(), 1234, "timeout round-trip");
    t.equal(typeof agent.supportedDiscoveryMethods(), "number",
            "supportedDiscoveryMethods() -> number");
    agent.stop();                       // idle stop is a no-op, never a crash
    t.equal(agent.error(), 0, "no error");
});

t.run("Bluetooth.central rejects non-devices", function () {
    // null and a QObject that is not a device handle both fail the type
    // check; a plain JS object is rejected by V4's own arg conversion.
    var threw1 = false, threw2 = false;
    try { Bluetooth.central(null); } catch (e1) { threw1 = true; }
    try {
        Bluetooth.central(new QBluetoothDeviceDiscoveryAgent());
    } catch (e2) { threw2 = true; }
    t.ok(threw1, "central(null) throws");
    t.ok(threw2, "central(<non-device QObject>) throws");
});

// ── live tier 1: scan (QOREJS_BT_SCAN=1) ──────────────────────────────────

if (Sys.getenv("QOREJS_BT_SCAN") === "1") {
    var agent = new QBluetoothDeviceDiscoveryAgent();
    var found = {}, sdBad = 0, sdSeen = 0;
    agent.deviceFound.connect(function (d) {
        found[d.address || d.deviceUuid] = d;
        // serviceData(): { "<braced uuid>": hex } like manufacturerData().
        var sd = d.serviceData();
        Object.keys(sd).forEach(function (k) {
            sdSeen++;
            if (!/^\{[0-9a-f-]{36}\}$/.test(k) || !/^([0-9a-f]{2})*$/.test(sd[k])) sdBad++;
        });
        var md = d.manufacturerData();
        var ids = [];
        for (var k in md) ids.push(k);
        console.log("  found:", d.name || "(anon)", d.address,
                    "rssi", d.rssi, ids.length ? "mfg " + ids.join(",") : "");
    });
    agent.setLowEnergyDiscoveryTimeout(5000);
    agent.start(agent.LowEnergyMethod);
    signalToPromise(agent, "finished").then(function () {
        t.run("live scan", function () {
            t.ok(true, "discovery finished (found " +
                Object.keys(found).length + " device(s))");
            t.equal(sdBad, 0, "serviceData() keys are braced uuids, values hex (" +
                    sdSeen + " entr(ies) seen)");
        });
        liveTier2();
    });
} else {
    liveTier2();
}

// ── live tier 2: GATT walk (QOREJS_BT_ADDR) ────────────────────────────────

function liveTier2() {
    var addr = Sys.getenv("QOREJS_BT_ADDR");
    if (!addr) {
        liveTier3();
        return;
    }

    // A discovery pass first: Bluetooth.central needs a device handle.
    var agent = new QBluetoothDeviceDiscoveryAgent();
    var target = null;
    agent.deviceFound.connect(function (d) {
        if (d.address === addr) target = d;
    });
    agent.setLowEnergyDiscoveryTimeout(8000);
    agent.start(agent.LowEnergyMethod);

    var scanDeadline = setTimeout(function () {
        console.error("FAIL: " + addr + " not seen in 8 s of scanning");
        exit(1);
    }, 12000);

    function pollForDevice() {
        setTimeout(function () {
            if (target) {
                clearTimeout(scanDeadline);
                agent.stop();
                gattWalk();
            } else {
                pollForDevice();
            }
        }, 200);
    }
    pollForDevice();

    function gattWalk() {
        var ctrl = Bluetooth.central(target);
        var svc = null, notifyChar = null, notified = 0, notifyHandle = null;

        ctrl.connected.connect(function () {
            ctrl.discoverServices();
        });
        ctrl.discoveryFinished.connect(function () {
            var uuids = ctrl.services();
            t.run("services discovered", function () {
                t.ok(uuids.length > 0, uuids.length + " service(s)");
            });
            // Walk the first service that yields characteristics.
            walkService(0);
        });
        ctrl.errorOccurred.connect(function (err) {
            console.error("FAIL: controller error " + err + ": " +
                          ctrl.errorString);
            exit(1);
        });

        function walkService(i) {
            var uuids = ctrl.services();
            if (i >= uuids.length) {
                finish();
                return;
            }
            svc = ctrl.createServiceObject(uuids[i]);
            if (!svc) { walkService(i + 1); return; }
            svc.stateChanged.connect(function (s) {
                if (s !== QLowEnergyService.RemoteServiceDiscovered)
                    return;
                var chars = svc.characteristics();
                if (chars.length === 0) { walkService(i + 1); return; }
                t.run("characteristics discovered", function () {
                    t.ok(chars.length > 0,
                         chars.length + " characteristic(s) in " + uuids[i]);
                });
                subscribeNotify(chars);
            });
            svc.discoverDetails();
        }

        function subscribeNotify(chars) {
            for (var j = 0; j < chars.length; j++) {
                if (chars[j].notifiable) { notifyChar = chars[j]; break; }
            }
            var readChar = null;
            for (var k = 0; k < chars.length; k++) {
                if (chars[k].readable) { readChar = chars[k]; break; }
            }
            var steps = (readChar ? 1 : 0) + (notifyChar ? 1 : 0);
            if (steps === 0) { finish(); return; }

            if (readChar) {
                svc.characteristicRead.connect(function (c, v) {
                    if (c !== readChar) return;
                    t.run("read", function () {
                        t.ok(c === readChar, "handle identity across signal");
                        t.ok(v !== undefined, "value arrived (" +
                            (v.byteLength || 0) + " bytes)");
                    });
                    if (--steps === 0) finish();
                });
                svc.readCharacteristic(readChar);
            }
            if (notifyChar) {
                notifyHandle = notifyChar;
                svc.characteristicChanged.connect(function (c, v) {
                    if (c !== notifyHandle) return;
                    notified++;
                });
                svc.descriptorWritten.connect(function (d) {
                    if (d !== notifyChar.cccd()) return;
                    // Notify live for 2 s, then finish.
                    setTimeout(function () {
                        t.run("notify", function () {
                            t.ok(notified > 0, notified + " notification(s)");
                        });
                        if (--steps === 0) finish();
                    }, 2000);
                });
                // The raw Qt CCCD recipe: write 0x0100 to enable notify.
                svc.writeDescriptor(notifyChar.cccd(), "\x01\x00");
            }
        }

        function finish() {
            var gone = setTimeout(function () {
                console.error("FAIL: no disconnect within 5 s");
                exit(1);
            }, 5000);
            ctrl.disconnected.connect(function () {
                clearTimeout(gone);
                liveTier3();
            });
            ctrl.disconnectFromDevice();
        }

        ctrl.connectToDevice();
    }
}

// ── live tier 3: nRF Connect sample server on a phone (QOREJS_BT_NRF) ───────

function fullUuid(s) {
    s = s.toLowerCase().replace(/[{}]/g, "");
    if (/^[0-9a-f]{4}$/.test(s)) s = "0000" + s;
    if (/^[0-9a-f]{8}$/.test(s)) s += "-0000-1000-8000-00805f9b34fb";
    return "{" + s + "}";
}

function liveTier3() {
    var want = Sys.getenv("QOREJS_BT_NRF");
    if (!want) {
        t.summary();
        exit(0);
        return;
    }
    var wantSvc = /^\{?([0-9a-f]{4}|[0-9a-f]{8}|[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12})\}?$/i.test(want)
        ? fullUuid(want) : null;

    var deadline = setTimeout(function () {
        console.error("FAIL: nRF tier did not finish in 60 s");
        exit(1);
    }, 60000);

    var agent = new QBluetoothDeviceDiscoveryAgent();
    var target = null;
    function consider(d) {
        if (target) return;
        var hit = wantSvc ? Array.from(d.serviceUuids()).indexOf(wantSvc) >= 0
                          : d.name === want;
        if (!hit) return;
        target = d;
        agent.stop();
        phone();
    }
    agent.deviceFound.connect(consider);
    agent.deviceUpdated.connect(consider);  // name/services can come later
    agent.finished.connect(function () {
        if (target) return;
        console.error("FAIL: " + want + " not seen in 15 s of scanning");
        exit(1);
    });
    agent.setLowEnergyDiscoveryTimeout(15000);
    agent.start(agent.LowEnergyMethod);

    function phone() {
        var ctrl = Bluetooth.central(target);
        var leaving = false;
        ctrl.errorOccurred.connect(function (err) {
            console.error("FAIL: controller error " + err + ": " +
                          ctrl.errorString);
            exit(1);
        });
        ctrl.disconnected.connect(function () {
            if (!leaving) {
                console.error("FAIL: phone dropped the link");
                exit(1);
                return;
            }
            clearTimeout(deadline);
            t.summary();
            exit(0);
        });
        ctrl.connected.connect(function () { ctrl.discoverServices(); });
        ctrl.discoveryFinished.connect(function () {
            var uuids = Array.from(ctrl.services());
            t.run("nrf: sample services present", function () {
                t.ok(uuids.indexOf(fullUuid("181c")) >= 0, "User Data 181c");
                t.ok(uuids.indexOf(fullUuid("180d")) >= 0, "Heart Rate 180d");
            });
            details("181c", writeReadBack);
        });

        // One service at a time, handles only: a full discovery would also
        // read the phone's own guarded services' values if walked.
        function details(uuid, then) {
            var svc = ctrl.createServiceObject(fullUuid(uuid));
            svc.stateChanged.connect(function (s) {
                if (s === QLowEnergyService.RemoteServiceDiscovered) then(svc);
            });
            svc.errorOccurred.connect(function (e) {
                console.error("FAIL: service " + uuid + " error " + e);
                exit(1);
            });
            svc.discoverDetails(QLowEnergyService.SkipValueDiscovery);
        }

        function writeReadBack(svc) {
            var c = svc.characteristic(fullUuid("2a8a"));
            var probe = "qorejs-" + Math.floor(Math.random() * 10000);
            var original = null, step = 0, written = null;
            svc.characteristicWritten.connect(function (ch, v) {
                if (ch !== c) return;
                written = ch;
                svc.readCharacteristic(c);
            });
            svc.characteristicRead.connect(function (ch, v) {
                if (ch !== c) return;
                if (step === 0) {           // original value
                    original = v;
                    step = 1;
                    svc.writeCharacteristic(c, probe);
                } else if (step === 1) {    // probe read back
                    var got = String(v);
                    t.run("nrf: write + read-back", function () {
                        t.ok(written === c, "characteristicWritten handle === c");
                        t.equal(got, probe, "read-back matches the write");
                    });
                    step = 2;
                    svc.writeCharacteristic(c, original);
                } else {                    // restored
                    heartRate();
                }
            });
            t.run("nrf: First Name handle", function () {
                t.ok(c !== null && c.readable && c.writable, "2a8a read+write");
            });
            svc.readCharacteristic(c);
        }

        function heartRate() {
            details("180d", function (svc) {
                var c = svc.characteristic(fullUuid("2a37"));
                var n = 0, armed = false;
                svc.descriptorWritten.connect(function (d) {
                    if (d === c.cccd()) armed = true;
                });
                svc.characteristicChanged.connect(function (ch) {
                    if (ch !== c || n++ > 0) return;
                    t.run("nrf: notify", function () {
                        t.ok(armed, "descriptorWritten before the first notify");
                        t.ok(true, "Heart Rate notification arrived");
                    });
                    leaving = true;
                    ctrl.disconnectFromDevice();
                });
                // The simulated heart rate ticks irregularly (1-3 s apart).
                setTimeout(function () {
                    if (n > 0) return;
                    console.error("FAIL: no Heart Rate notification in 10 s");
                    exit(1);
                }, 10000);
                svc.writeDescriptor(c.cccd(), "\x01\x00");
            });
        }

        ctrl.connectToDevice();
    }
}
