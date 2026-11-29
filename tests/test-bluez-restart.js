#!/usr/bin/env qorejs
// requires: bluetooth dbus
// The BlueZ elements survive a bluetoothd restart (JsBluezObject's Lost
// state): against tests/helpers/fake-bluez.py on the SESSION bus.
//   - registered LEAdvertisement / GattServer / PairingAgent: the daemon goes
//     (releasing advert + agent first, like bluetoothd) ⇒ registered false,
//     active kept; it comes back (adapter late, like a
//     real bluetoothd) ⇒ all three register anew, no errorOccurred
//   - deactivated while the daemon is gone ⇒ Idle, not re-registered
//   - a FIRST activation without a daemon still fails and drops `active`
var t = require("../lib/test");
var bt = require("qore:bluetooth");

var FAKE = __dirname + "/helpers/fake-bluez.py";
var guard = setTimeout(function () { console.error("FAIL: timeout"); exit(1); }, 40000);

var fake = null, fakeLog = "";
function startFake(args) {
    return new Promise(function (resolve, reject) {
        var p = new QProcess(), buf = "";
        p.setProcessChannelMode(QProcess.ForwardedErrorChannel);
        p.readyReadStandardOutput.connect(function () {
            var s = p.readAllStandardOutput().toString();
            fakeLog += s;
            buf += s;
            if (buf.indexOf("READY") >= 0 && fake !== p) { fake = p; resolve(); }
        });
        p.finished.connect(function () { if (fake !== p) reject(new Error("fake-bluez exited")); });
        p.start("python3", [FAKE].concat(args || []));
    });
}
function stopFake() {
    return new Promise(function (resolve) {
        var p = fake;
        fake = null;
        p.finished.connect(function () { resolve(); });
        p.terminate();
    });
}
function count(what) { return fakeLog.split("\n").filter(function (l) { return l.indexOf(what + " ") === 0; }).length; }

function waitFor(cond, ms, label) {
    return new Promise(function (resolve, reject) {
        var t0 = Date.now();
        var iv = setInterval(function () {
            if (cond()) { clearInterval(iv); resolve(); }
            else if (Date.now() - t0 > ms) { clearInterval(iv); reject(new Error("waiting for " + label)); }
        }, 25);
    });
}

var errors = [];
function make(kind) {
    var o = new bt[kind]();
    o.bus = "session";
    o.errorOccurred.connect(function (m) { errors.push(kind + ": " + m); });
    return o;
}
var adv = make("LEAdvertisement");
adv.localName = "rst";
var server = make("GattServer");
var svc = new bt.GattService();
svc.uuid = "5f8a0001-2c4e-4d7b-9a61-3e0c7b1d9f42";
var ch = new bt.GattCharacteristic();
ch.uuid = "5f8a0002-2c4e-4d7b-9a61-3e0c7b1d9f42";
ch.flags = ["read"];
svc.addCharacteristic(ch);
server.addService(svc);
var agent = make("PairingAgent");
var all = [adv, server, agent];
function allRegistered() { return all.every(function (o) { return o.registered; }); }
function noneRegistered() { return all.every(function (o) { return !o.registered; }); }

startFake().then(function () {
    all.forEach(function (o) { o.active = true; });
    return waitFor(allRegistered, 5000, "first registration");
}).then(function () {
    return stopFake();
}).then(function () {
    return waitFor(noneRegistered, 5000, "registered to drop");
}).then(function () {
    t.run("daemon gone", function () {
        t.equal(count("Released"), 2, "the daemon released advert + agent on its way down");
        t.ok(all.every(function (o) { return o.active; }), "active kept on all three");
        t.equal(errors.length, 0, "no errorOccurred (" + errors.join("; ") + ")");
    });
    // Adapter 1 s late: the first register calls fail and are retried.
    return startFake(["--adapter-delay", "1.0"]);
}).then(function () {
    return waitFor(allRegistered, 8000, "re-registration");
}).then(function () {
    t.run("daemon back", function () {
        t.equal(count("RegisterAdvertisement"), 2, "advertisement registered again");
        t.equal(count("RegisterApplication"), 2, "GATT application registered again");
        t.equal(count("RegisterAgent"), 2, "agent registered again");
        t.equal(errors.length, 0, "no errorOccurred (" + errors.join("; ") + ")");
    });
    return stopFake();
}).then(function () {
    return waitFor(noneRegistered, 5000, "registered to drop (2)");
}).then(function () {
    adv.active = false;                      // while the daemon is gone
    return startFake();
}).then(function () {
    return waitFor(function () { return server.registered && agent.registered; }, 5000, "server + agent back");
}).then(function () {
    return new Promise(function (r) { setTimeout(r, 300); });
}).then(function () {
    t.run("deactivated while gone", function () {
        t.equal(adv.registered, false, "not registered");
        t.equal(adv.active, false, "stays inactive");
        t.equal(count("RegisterAdvertisement"), 2, "not registered with the new daemon");
    });
    return stopFake();
}).then(function () {
    var fresh = new bt.LEAdvertisement();
    fresh.bus = "session";
    return new Promise(function (resolve) {
        fresh.errorOccurred.connect(function (m) { resolve([fresh, m]); });
        fresh.active = true;
    });
}).then(function (r) {
    t.run("first activation without a daemon", function () {
        t.ok(/ServiceUnknown|NameHasNoOwner/.test(r[1]), "fails (" + r[1] + ")");
        t.equal(r[0].active, false, "active dropped");
    });
    all.forEach(function (o) { o.active = false; });
    clearTimeout(guard);
    t.summary();                             // exits
}).catch(function (e) {
    console.error("FAIL: " + e + "\n--- fake-bluez log ---\n" + fakeLog);
    if (fake) fake.kill();
    exit(1);
});
