#!/usr/bin/env qorejs
// requires: bluetooth
// Qore.Bluetooth unit test. Two tiers:
//   - hardware-free (always runs): namespace shape, enum pins, error paths
//   - live radio (env-gated): QOREJS_BT_SCAN=1 -> 5 s scan asserts
//     discoveryFinished (NOT device count — a quiet room must not flake);
//     QOREJS_BT_ADDR=XX:XX:XX:XX:XX:XX -> full GATT walk against a real
//     peripheral (connect, services, details, read, CCCD notify, disconnect).
// A scripted peer for the live walk: tests/helpers/bt-peripheral.py (PyQt6
// peripheral, best-effort — BlueZ may refuse advertising without
// experimental flags).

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
    var found = {};
    agent.deviceFound.connect(function (d) {
        found[d.address || d.deviceUuid] = d;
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
        t.summary();
        exit(0);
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
            ctrl.disconnected.connect(function () {
                t.summary();
                exit(0);
            });
            ctrl.disconnectFromDevice();
            setTimeout(function () {
                console.error("FAIL: no disconnect within 5 s");
                exit(1);
            }, 5000);
        }

        ctrl.connectToDevice();
    }
}
