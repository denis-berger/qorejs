#!/usr/bin/env qorejs
// requires: bluetooth dbus
// PairingAgent (Qore.Bluetooth, C++). Two tiers:
//   - no radio (always runs): the exported org.bluez.Agent1 on the SESSION
//     bus (no BlueZ, so RegisterAgent fails — the export stays) driven from
//     ANOTHER process with gdbus the way BlueZ would: fixed passkey,
//     unanswered requests reject, sync / deferred / rejected answers, value
//     checks, notices, Release; refused options; a deferred request the
//     script drops is answered Failed when gc() collects it, a kept one
//     survives gc().
//   - live (QOREJS_BT_AGENT=1): register as the default agent with the real
//     BlueZ, then unregister (no pairing happens).
var t = require("../lib/test");
var bt = require("qore:bluetooth");
var dbus = require("qore:dbus");

var session = new dbus.DBusConnection("session").baseService();
var DEV = "objectpath '/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF'";
var guard = setTimeout(function () { console.error("FAIL: timeout"); exit(1); }, 30000);

function gdbus(path, method, args, cb) {
    var p = new QProcess(), out = "";
    p.setProcessChannelMode(QProcess.MergedChannels);
    p.readyRead.connect(function () { out += p.readAllStandardOutput().toString(); });
    p.finished.connect(function () { cb(out.trim()); });
    p.start("gdbus", ["call", "--session", "--timeout", "5", "--dest", session,
                      "--object-path", path, "--method", "org.bluez.Agent1." + method]
                     .concat(args));
}

function runCalls(agent, calls, done) {
    var got = {};
    (function next(i) {
        if (i === calls.length) { done(got); return; }
        gdbus(agent.path, calls[i][1], calls[i][2], function (out) {
            got[calls[i][0]] = out;
            next(i + 1);
        });
    })(0);
}

function has(s, needle) { return String(s).indexOf(needle) !== -1; }

function activate(agent) {
    return new Promise(function (resolve) {
        agent.errorOccurred.connect(function once(m) {
            agent.errorOccurred.disconnect(once);
            resolve(m);
        });
        agent.active = true;
    });
}

function make(props) {
    var a = new bt.PairingAgent();
    a.bus = "session";
    Object.keys(props).forEach(function (k) { a[k] = props[k]; });
    return a;
}

t.run("refused options", function () {
    [[{ capability: "Telepathy" }, "capability must be"],
     [{ passkey: 1000000 }, "0..999999"],
     [{ pinCode: "x".repeat(17) }, "1..16"]].forEach(function (c) {
        var a = make(c[0]), msg = "";
        a.errorOccurred.connect(function (m) { msg = m; });
        a.active = true;
        t.ok(has(msg, c[1]) && !a.active, JSON.stringify(c[0]) + " (" + msg + ")");
    });
    t.equal(new bt.PairingAgent().capability, "KeyboardDisplay", "default capability");
});

var fixed = make({ passkey: 123456 });
var shownFixed = 0;
fixed.passkeyDisplayed.connect(function () { shownFixed++; });

activate(fixed).then(function (err) {
    t.run("activation without BlueZ", function () {
        t.ok(has(err, "RegisterAgent") && has(err, "ServiceUnknown"), "BlueZ error (" + err + ")");
    });
    runCalls(fixed, [
        ["passkey", "RequestPasskey", [DEV]],
        ["confirm", "RequestConfirmation", [DEV, "uint32 1"]],
        ["pin", "RequestPinCode", [DEV]],
        ["authz", "RequestAuthorization", [DEV]],
        ["display", "DisplayPasskey", [DEV, "uint32 7", "uint16 0"]],
        ["cancel", "Cancel", []]
    ], function (got) {
        t.run("fixed passkey, no handlers", function () {
            t.equal(got.passkey, "(uint32 123456,)", "RequestPasskey -> the fixed passkey");
            t.ok(has(got.confirm, "org.bluez.Error.Rejected"), "RequestConfirmation rejected (" +
                 got.confirm + ")");
            t.ok(has(got.pin, "org.bluez.Error.Rejected"), "RequestPinCode rejected");
            t.ok(has(got.authz, "org.bluez.Error.Rejected"), "RequestAuthorization rejected");
            t.equal(got.display, "()", "DisplayPasskey answered");
            t.equal(shownFixed, 1, "passkeyDisplayed fired");
            t.equal(got.cancel, "()", "Cancel answered");
        });
        handlersStage();
    });
}).catch(function (e) { console.error("FAIL: " + e); exit(1); });

function handlersStage() {
    var agent = make({ capability: "DisplayYesNo" });
    var shown = null, canceled = 0, released = 0, seen = {};
    agent.passkeyRequested.connect(function (r) {
        seen.passkeyAddress = r.address;
        r.defer();
        setTimeout(function () { r.resolve(654321); }, 30);
    });
    agent.pinCodeRequested.connect(function (r) { r.resolve("x".repeat(17)); });   // too long
    agent.confirmationRequested.connect(function (r) {
        seen.confirmPasskey = r.passkey;
        r.resolve(r.passkey === 111111);
    });
    agent.authorizationRequested.connect(function (r) {
        if (seen.authz) r.resolve(); else r.reject("Canceled");
        seen.authz = true;
    });
    agent.serviceAuthorizationRequested.connect(function (r) {
        if (r.uuid === "0000180d-0000-1000-8000-00805f9b34fb") r.reject("Rejected", "not that one");
        else r.resolve(true);
    });
    agent.passkeyDisplayed.connect(function (address, passkey, entered) {
        shown = [address, passkey, entered];
    });
    agent.canceled.connect(function () { canceled++; });
    agent.released.connect(function () { released++; });
    activate(agent).then(function () {
        runCalls(agent, [
            ["passkey", "RequestPasskey", [DEV]],
            ["pin", "RequestPinCode", [DEV]],
            ["confirmYes", "RequestConfirmation", [DEV, "uint32 111111"]],
            ["confirmNo", "RequestConfirmation", [DEV, "uint32 222222"]],
            ["authz", "RequestAuthorization", [DEV]],
            ["authzEmpty", "RequestAuthorization", [DEV]],
            ["svcNo", "AuthorizeService", [DEV, "'0000180d-0000-1000-8000-00805f9b34fb'"]],
            ["svcYes", "AuthorizeService", [DEV, "'0000fff0-0000-1000-8000-00805f9b34fb'"]],
            ["display", "DisplayPasskey", [DEV, "uint32 42", "uint16 3"]],
            ["cancel", "Cancel", []],
            ["release", "Release", []],
            ["afterRelease", "Cancel", []]
        ], function (got) {
            t.run("handlers: deferred, sync, reject(), value checks", function () {
                t.equal(got.passkey, "(uint32 654321,)", "deferred passkey");
                t.equal(seen.passkeyAddress, "AA:BB:CC:DD:EE:FF", "request.address");
                t.ok(has(got.pin, "Rejected") && has(got.pin, "1..16"),
                     "over-long PIN rejected (" + got.pin + ")");
                t.equal(got.confirmYes, "()", "confirmation accepted (true)");
                t.ok(has(got.confirmNo, "org.bluez.Error.Rejected"), "confirmation refused (false)");
                t.equal(seen.confirmPasskey, 222222, "request.passkey");
                t.ok(has(got.authz, "org.bluez.Error.Canceled"), "reject('Canceled') (" + got.authz + ")");
                t.ok(has(got.authzEmpty, "org.bluez.Error.Rejected"),
                     "resolve() without a value refuses (" + got.authzEmpty + ")");
                t.ok(has(got.svcNo, "org.bluez.Error.Rejected") && has(got.svcNo, "not that one"),
                     "reject with a message (" + got.svcNo + ")");
                t.equal(got.svcYes, "()", "resolve(true) accepted");
            });
            t.run("notices and Release", function () {
                t.equal(got.display, "()", "DisplayPasskey answered");
                t.equal(shown && shown.join(","), "AA:BB:CC:DD:EE:FF,42,3",
                        "passkeyDisplayed(address, passkey, entered)");
                t.equal(canceled, 1, "canceled fired");
                t.equal(got.release, "()", "Release answered");
                t.equal(released, 1, "released fired");
                t.equal(agent.active, false, "Release leaves active false");
                t.ok(has(got.afterRelease, "UnknownObject") || has(got.afterRelease, "UnknownMethod"),
                     "export gone after Release (" + got.afterRelease + ")");
            });
            gcStage();
        });
    });
}

// Deferred requests are JS-owned: one the script lets go of is collected and
// its destructor answers Failed; one the script keeps survives gc().
function gcStage() {
    var agent = make({});
    var kept = null;
    function collectSoon() {
        setTimeout(function () { gc(); }, 0);
        setTimeout(function () { gc(); }, 50);
    }
    agent.passkeyRequested.connect(function (r) { r.defer(); collectSoon(); });
    agent.pinCodeRequested.connect(function (r) {
        r.defer();
        kept = r;
        collectSoon();
        setTimeout(function () { kept.resolve("1234"); }, 200);
    });
    activate(agent).then(function () {
        runCalls(agent, [
            ["dropped", "RequestPasskey", [DEV]],
            ["kept", "RequestPinCode", [DEV]]
        ], function (got) {
            t.run("deferred requests and gc()", function () {
                t.ok(has(got.dropped, "org.bluez.Error.Failed") &&
                     has(got.dropped, "request dropped unanswered"),
                     "dropped request answered Failed (" + got.dropped + ")");
                t.equal(got.kept, "('1234',)", "kept request survives gc(), answers later");
            });
            clearTimeout(guard);
            if (Sys.getenv("QOREJS_BT_AGENT") !== "1") { t.summary(); exit(0); return; }
            live();
        });
    });
}

function live() {
    var agent = new bt.PairingAgent();
    agent.capability = "NoInputNoOutput";
    agent.defaultAgent = true;
    var timer = setTimeout(function () { console.error("FAIL: live tier timeout"); exit(1); }, 10000);
    var errors = [];
    agent.errorOccurred.connect(function (m) { errors.push(m); });
    agent.registeredChanged.connect(function () {
        if (agent.registered) { agent.active = false; return; }
        clearTimeout(timer);
        t.run("live: BlueZ accepted the default agent, then unregistered", function () {
            t.equal(errors.length, 0, "no errors (" + errors.join("; ") + ")");
        });
        t.summary();
        exit(0);
    });
    agent.active = true;
}
