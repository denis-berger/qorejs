#!/usr/bin/env qorejs
// requires: dbus
var { QDBusInterface } = require('qore:dbus');
// Roundtrip D-Bus test: starts a Python server, exercises all QDBusInterface
// methods and type conversions, then kills the server.
//
// Server: tests/helpers/dbus-server.py
// Service: io.qorejs.Test  /io/qorejs/Test  io.qorejs.Test

var t = require("../lib/test");

var SERVER    = __dirname + "/helpers/dbus-server.py";
var SERVICE   = "io.qorejs.Test";
var OBJ_PATH  = "/io/qorejs/Test";
var INTERFACE = "io.qorejs.Test";

var server = new QProcess();
server.setProcessChannelMode(QProcess.MergedChannels);
server.start("python3", [SERVER]);

// Wait for "ready\n" before making any calls.
function waitForReady(fn) {
    var buf = "";
    var timer = setTimeout(function () {
        console.error("FAIL: D-Bus server did not print 'ready' within 5 s");
        server.kill();
        exit(1);
    }, 5000);

    function check() {
        buf += server.readAllStandardOutput().toString();
        if (buf.indexOf("ready") !== -1) {
            clearTimeout(timer);
            fn();
        }
    }
    server.readyRead.connect(check);
    check();
}

waitForReady(function () {
    var iface = new QDBusInterface(SERVICE, OBJ_PATH, INTERFACE, "session");

    // ── Accessors ─────────────────────────────────────────────────────────────
    t.run("accessors", function () {
        t.ok(iface.isValid(),                    "isValid()");
        t.equal(iface.serviceName(), SERVICE,    "serviceName()");
        t.equal(iface.objectPath(),  OBJ_PATH,   "objectPath()");
        t.equal(iface.ifaceName(),   INTERFACE,  "ifaceName()");
    });

    // ── Synchronous calls ─────────────────────────────────────────────────────
    t.run("Hello — string arg, string return", function () {
        var r = iface.call("Hello", ["qorejs"]);
        t.ok(r !== undefined, "call succeeded");
        t.equal(r[0], "Hello, qorejs!", "return value");
    });

    t.run("Add — int args, int return", function () {
        var r = iface.call("Add", [21, 21]);
        t.ok(r !== undefined, "call succeeded");
        t.equal(r[0], 42, "21 + 21 = 42");
    });

    t.run("Echo — variant(string) roundtrip", function () {
        var r = iface.call("Echo", ["ping"]);
        t.ok(r !== undefined, "call succeeded");
        t.equal(r[0], "ping", "echo string");
    });

    t.run("Negate — bool arg, bool return", function () {
        var r = iface.call("Negate", [true]);
        t.ok(r !== undefined, "call succeeded");
        t.equal(r[0], false, "Negate(true) == false");
        var r2 = iface.call("Negate", [false]);
        t.equal(r2[0], true, "Negate(false) == true");
    });

    t.run("Range — array return", function () {
        var r = iface.call("Range", [4]);
        t.ok(r !== undefined, "call succeeded");
        var arr = r[0];
        t.equal(arr.length, 4, "length 4");
        t.equal(arr[0], 0, "[0] == 0");
        t.equal(arr[3], 3, "[3] == 3");
    });

    t.run("Info — dict return (QVariantMap → JS object)", function () {
        var r = iface.call("Info", []);
        t.ok(r !== undefined, "call succeeded");
        var obj = r[0];
        t.equal(obj.version, "1.0",  "version field");
        t.equal(obj.count,   42,     "count field");
    });

    t.run("RaiseFault — error path", function () {
        var r = iface.call("RaiseFault", []);
        t.ok(r === undefined,              "failed call returns undefined");
        t.ok(iface.lastError().length > 0, "lastError(): " + iface.lastError());
    });

    // ── Async call ────────────────────────────────────────────────────────────
    // subscribe() test runs after this; callAsync result feeds into the chain.
    var asyncDone = false;
    iface.callAsync("Hello", ["async"], function (args, err) {
        t.ok(!err,                        "callAsync: no error — " + err);
        t.equal(args[0], "Hello, async!", "callAsync: reply matches");
        asyncDone = true;
        runSubscribeTest();
    });

    setTimeout(function () {
        if (!asyncDone) {
            console.error("FAIL: callAsync did not complete within 5 s");
            server.kill();
            exit(1);
        }
    }, 5000);

    // ── subscribe() ───────────────────────────────────────────────────────────
    // subscribe() must be called before EmitGreeting triggers the signal.
    var received = null;
    var subscribeOk = iface.subscribe("Greeting", function (sigArgs) {
        received = sigArgs[0];
    });

    function runSubscribeTest() {
        t.run("subscribe — connect before signal fires", function () {
            t.ok(subscribeOk, "subscribe() returned true");
        });

        // Trigger the signal by calling EmitGreeting, then poll for receipt.
        iface.call("EmitGreeting", ["world"]);

        // Give the event loop a tick to deliver the signal.
        var waited = 0;
        var poll = setInterval(function () {
            waited += 50;
            if (received !== null) {
                clearInterval(poll);
                t.run("subscribe — signal received", function () {
                    t.equal(received, "Hello, world!", "signal arg: " + received);
                });
                finish();
            } else if (waited >= 2000) {
                clearInterval(poll);
                t.run("subscribe — signal received", function () {
                    t.ok(false, "signal not received within 2 s");
                });
                finish();
            }
        }, 50);
    }

    function finish() {
        server.terminate();
        signalToPromise(server, "finished").then(function () {
            t.summary();
        });
    }
});
