#!/usr/bin/env qorejs
// requires: network
var { QHostInfo, QNetworkInterface } = require('qore:network');
// QNetworkInterface (sync, local) + QHostInfo (async DNS) bindings. Kept
// offline-safe: only resolves names/addresses backed by /etc/hosts (localhost,
// 127.0.0.1), never the public internet, so it passes in a sandboxed runner.
function fail(msg) { console.error("FAIL: " + msg); exit(1); }
function ok(c, msg) { if (!c) fail(msg); }

// Watchdog: never let a stalled lookup hang the suite.
var guard = setTimeout(function () { fail("timed out"); }, 8000);

// --- QNetworkInterface: synchronous, no network ---
var ifaces = QNetworkInterface.allInterfaces();
ok(ifaces.length > 0, "allInterfaces() returns entries");
var loop = ifaces.filter(function (i) { return i.flags.isLoopBack; })[0];
ok(loop, "a loopback interface exists");
ok(loop.addresses.some(function (a) { return a.ip === "127.0.0.1"; }),
   "loopback carries 127.0.0.1");
ok(typeof loop.name === "string" && loop.name.length > 0, "interface has a name");

var addrs = QNetworkInterface.allAddresses();
ok(addrs.indexOf("127.0.0.1") !== -1, "allAddresses() includes 127.0.0.1");

// --- QHostInfo: synchronous local names ---
ok(typeof QHostInfo.localHostName() === "string" && QHostInfo.localHostName().length > 0,
   "localHostName() is a non-empty string");
ok(typeof QHostInfo.localDomainName() === "string", "localDomainName() is a string");

// --- QHostInfo: async forward + reverse (localhost is in /etc/hosts) ---
QHostInfo.lookup("localhost").then(function (result) {
    ok(Array.isArray(result), "lookup() resolves a real Array");
    ok(result.some(function (a) { return a === "127.0.0.1" || a === "::1"; }),
       "localhost resolves to a loopback address");
    // Invalid address must reject (synchronous validation), not resolve.
    return QHostInfo.reverse("not-an-ip").then(
        function () { fail("reverse(invalid) should reject"); },
        function (e) { ok(/invalid address/.test(e.message), "reverse rejects bad address"); });
}).then(function () {
    clearTimeout(guard);
    console.log("host-info: OK");
    exit(0);
}).catch(function (e) {
    fail("unexpected rejection: " + e.message);
});
