#!/usr/bin/env qorejs
// requires: dbus
// lib/bluez-agent.js — the pairing agent, without a radio:
//   * option validation, addressOf();
//   * the exported org.bluez.Agent1 driven over D-Bus exactly as BlueZ would,
//     from ANOTHER process (gdbus; Promise handlers delay the reply, which
//     Qt's in-process loop refuses) on the SESSION bus (BlueZ's system-bus
//     policy refuses a user's calls to an Agent1): fixed passkey, missing
//     handlers reject, sync / Promise / error() answers, value checks,
//     Display* notices, Release;
//   * QOREJS_BT_AGENT=1: RegisterAgent + RequestDefaultAgent with the real
//     BlueZ, then UnregisterAgent (no pairing happens).
var t = require("../lib/test");
var dbus = require("qore:dbus");
var bluez = require("../lib/bluez-agent");
var Agent = bluez.Agent;

var DEV = "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF";
var session = new dbus.DBusConnection("session").baseService();

function rejects(fn, needle, what) {
    var msg = "";
    try { fn(); } catch (e) { msg = String(e); }
    t.ok(msg.indexOf(needle) !== -1, what + " (" + msg + ")");
}

function gdbus(agent, method, args, cb) {
    var p = new QProcess(), out = "";
    p.setProcessChannelMode(QProcess.MergedChannels);
    p.readyRead.connect(function () { out += p.readAllStandardOutput().toString(); });
    p.finished.connect(function () { cb(out.trim()); });
    p.start("gdbus", ["call", "--session", "--timeout", "5", "--dest", session,
                      "--object-path", agent.path,
                      "--method", "org.bluez.Agent1." + method].concat(args));
}

// [key, method, args] one after another; each output lands in got[key].
function runCalls(agent, calls, done) {
    var got = {};
    (function next(i) {
        if (i === calls.length) { done(got); return; }
        gdbus(agent, calls[i][1], calls[i][2], function (out) {
            got[calls[i][0]] = out;
            next(i + 1);
        });
    })(0);
}

function has(s, needle) { return String(s).indexOf(needle) !== -1; }

t.run("validation", function () {
    rejects(function () { new Agent({ Bogus: 1 }); }, "unknown option", "unknown option");
    rejects(function () { new Agent({ Capability: "Telepathy" }); }, "Capability must be",
            "bad capability");
    rejects(function () { new Agent({ Passkey: 1000000 }); }, "0..999999", "passkey range");
    rejects(function () { new Agent({ PinCode: "" }); }, "1..16", "empty PIN");
    rejects(function () { new Agent({ RequestPasskey: 5 }); }, "must be a function",
            "non-function handler");
    t.equal(new Agent().capability, "KeyboardDisplay", "default capability");
    t.equal(bluez.addressOf(DEV), "AA:BB:CC:DD:EE:FF", "addressOf");
    t.equal(bluez.addressOf("/org/bluez/hci0"), "", "addressOf non-device");
});

// Fixed passkey, nothing else: every other request is rejected.
var fixed = new Agent({ bus: "session", Passkey: 123456 });
fixed._export();
runCalls(fixed, [
    ["passkey", "RequestPasskey", ["objectpath '" + DEV + "'"]],
    ["confirm", "RequestConfirmation", ["objectpath '" + DEV + "'", "uint32 1"]],
    ["pin", "RequestPinCode", ["objectpath '" + DEV + "'"]],
    ["authz", "RequestAuthorization", ["objectpath '" + DEV + "'"]],
    ["display", "DisplayPasskey", ["objectpath '" + DEV + "'", "uint32 7", "uint16 0"]],
    ["cancel", "Cancel", []]
], function (got) {
    t.run("fixed passkey, no handlers", function () {
        t.equal(got.passkey, "(uint32 123456,)", "RequestPasskey -> the fixed passkey");
        t.ok(has(got.confirm, "org.bluez.Error.Rejected"), "RequestConfirmation rejected (" +
             got.confirm + ")");
        t.ok(has(got.pin, "org.bluez.Error.Rejected"), "RequestPinCode rejected");
        t.ok(has(got.authz, "org.bluez.Error.Rejected"), "RequestAuthorization rejected");
        t.equal(got.display, "()", "DisplayPasskey without a handler is fine");
        t.equal(got.cancel, "()", "Cancel without a handler is fine");
    });
    fixed._teardown();
    handlersStage();
});

function handlersStage() {
    var later = function (v) {
        return new Promise(function (r) { setTimeout(function () { r(v); }, 30); });
    };
    var shown = null, canceled = 0, released = 0;
    var agent = new Agent({
        bus: "session",
        Capability: "DisplayYesNo",
        RequestPasskey: function (device) { return later(654321); },
        RequestPinCode: function (device) { return "x".repeat(17); },      // too long
        RequestConfirmation: function (device, passkey) { return passkey === 111111; },
        RequestAuthorization: function (device) {
            return later().then(function () { throw bluez.error("Canceled"); });
        },
        AuthorizeService: function (device, uuid) {
            if (uuid === "0000180d-0000-1000-8000-00805f9b34fb") throw new Error("not that one");
            return later(true);
        },
        DisplayPasskey: function (device, passkey, entered) {
            shown = [bluez.addressOf(device), passkey, entered];
        },
        Cancel: function () { canceled++; }
    });
    agent.onRelease = function () { released++; };
    agent._export();
    var dev = "objectpath '" + DEV + "'";
    runCalls(agent, [
        ["passkey", "RequestPasskey", [dev]],
        ["pin", "RequestPinCode", [dev]],
        ["confirmYes", "RequestConfirmation", [dev, "uint32 111111"]],
        ["confirmNo", "RequestConfirmation", [dev, "uint32 222222"]],
        ["authz", "RequestAuthorization", [dev]],
        ["svcNo", "AuthorizeService", [dev, "'0000180d-0000-1000-8000-00805f9b34fb'"]],
        ["svcYes", "AuthorizeService", [dev, "'0000fff0-0000-1000-8000-00805f9b34fb'"]],
        ["display", "DisplayPasskey", [dev, "uint32 42", "uint16 3"]],
        ["cancel", "Cancel", []],
        ["release", "Release", []],
        ["afterRelease", "Cancel", []]
    ], function (got) {
        t.run("handlers: sync, Promise, error(), value checks", function () {
            t.equal(got.passkey, "(uint32 654321,)", "Promise passkey");
            t.ok(has(got.pin, "Rejected") && has(got.pin, "1..16"),
                 "over-long PIN rejected (" + got.pin + ")");
            t.equal(got.confirmYes, "()", "confirmation accepted (true)");
            t.ok(has(got.confirmNo, "org.bluez.Error.Rejected"), "confirmation refused (false)");
            t.ok(has(got.authz, "org.bluez.Error.Canceled"),
                 "rejection with error('Canceled') -> Canceled (" + got.authz + ")");
            t.ok(has(got.svcNo, "org.bluez.Error.Rejected") && has(got.svcNo, "not that one"),
                 "thrown Error -> Rejected with its text (" + got.svcNo + ")");
            t.equal(got.svcYes, "()", "Promise of true accepted");
        });
        t.run("notices and Release", function () {
            t.equal(got.display, "()", "DisplayPasskey answered");
            t.equal(shown && shown.join(","), "AA:BB:CC:DD:EE:FF,42,3",
                    "DisplayPasskey got device, passkey, entered");
            t.equal(canceled, 1, "Cancel handler ran");
            t.equal(got.release, "()", "Release answered");
            t.equal(released, 1, "onRelease fired");
            t.ok(has(got.afterRelease, "UnknownObject") || has(got.afterRelease, "UnknownMethod"),
                 "export gone after Release (" + got.afterRelease + ")");
        });
        if (Sys.getenv("QOREJS_BT_AGENT") !== "1") { t.summary(); exit(0); return; }
        live();
    });
}

function live() {
    var agent = new Agent({ Capability: "NoInputNoOutput" });
    var guard = setTimeout(function () { console.error("FAIL: live tier timeout"); exit(1); }, 10000);
    agent.register({ default: true }).then(function () {
        t.run("live: BlueZ accepted the agent as default", function () { t.ok(agent._registered); });
        return agent.unregister();
    }).then(function () {
        clearTimeout(guard);
        t.run("live: unregistered", function () { t.ok(!agent._registered && !agent._obj); });
        t.summary();
        exit(0);
    }).catch(function (e) { console.error("FAIL: " + e); exit(1); });
}
