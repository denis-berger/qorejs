#!/usr/bin/env qorejs
// requires: dbus
var { QDBusInterface } = require('qore:dbus');
// Test QDBusInterface against org.freedesktop.DBus which is always available
// on the session bus. Tests: synchronous call, async call, lastError on bad call.

var t = require("../lib/test");

var iface = new QDBusInterface(
    "org.freedesktop.DBus",
    "/org/freedesktop/DBus",
    "org.freedesktop.DBus",
    "session"
);

t.run("isValid", function () {
    t.ok(iface.isValid(), "session bus interface is valid");
    t.equal(iface.serviceName(), "org.freedesktop.DBus", "service name");
    t.equal(iface.ifaceName(),   "org.freedesktop.DBus", "interface name");
});

t.run("synchronous call — ListNames", function () {
    var result = iface.call("ListNames", []);
    t.ok(result !== undefined, "call() returns a value");
    // result[0] is the first return value: an array of well-known names
    t.ok(result.length > 0, "result has at least one element");
    // The DBus daemon itself must be in the list
    var names = result[0];
    var found = false;
    for (var i = 0; i < names.length; i++) {
        if (names[i] === "org.freedesktop.DBus") { found = true; break; }
    }
    t.ok(found, "org.freedesktop.DBus in ListNames result");
});

t.run("synchronous call — GetId", function () {
    var result = iface.call("GetId", []);
    t.ok(result !== undefined, "GetId returns a value");
    t.ok(typeof result[0] === "string" && result[0].length > 0, "bus ID is a non-empty string");
});

t.run("synchronous call — error path", function () {
    var result = iface.call("NoSuchMethod", []);
    t.ok(result === undefined, "unknown method returns undefined");
    t.ok(iface.lastError().length > 0, "lastError() is set after failed call");
});

t.run("async call — ListNames", function () {
    // callAsync is async; register a callback that calls exit on completion.
    // t.run() is synchronous, so we use a flag checked in summary via exit.
    var done = false;
    iface.callAsync("ListNames", [], function (args, error) {
        t.ok(!error, "async ListNames: no error — " + error);
        t.ok(args.length > 0, "async ListNames: result has elements");
        done = true;
        t.summary();
    });
    // Guard: if callback never fires, auto-quit will not happen (EventTracker
    // retain). A timer ensures we don't hang the test suite.
    setTimeout(function () {
        if (!done) {
            console.error("FAIL: callAsync did not complete within 3 s");
            exit(1);
        }
    }, 3000);
});
// Note: t.summary() is called inside the async callback above.
