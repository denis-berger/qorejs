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

    // ── Typed calls (optional signature) ─────────────────────────────────────
    t.run("typed call — the signature reaches the wire", function () {
        function desc(args, sig) { var r = iface.call("Describe", args, sig); return r && r[0]; }
        t.equal(desc([-1, 2, 7, 65535, "x"], "iuyqs"), 'iuyqs|[-1,2,7,65535,"x"]', "scalars incl. y/q");
        t.equal(desc([300, 7], "nq"), 'nq|[300,7]', "n/q are not sent as i");
        t.equal(desc([["path=/", "v=1"]], "aay"),
                'aay|[[[112,97,116,104,61,47],[118,61,49]]]', "aay from strings (UTF-8)");
        t.equal(desc([[1, 2, 255]], "ay"), 'ay|[[1,2,255]]', "ay from numbers");
        t.equal(desc([["a", "b"]], "as"), 'as|[["a","b"]]', "as");
        t.equal(desc([[]], "au"), 'au|[[]]', "empty array keeps its element type");
        t.equal(desc([{ a: 1, b: 2 }], "a{su}"), 'a{su}|[{"a":1,"b":2}]', "dict");
        t.equal(desc([{ k: "v", n: 3 }], "a{sv}"), 'a{sv}|[{"k":"v","n":3.0}]', "a{sv}: a number in v is a double");
        t.equal(desc([{ 7: "x" }], "a{is}"), 'a{is}|[{"7":"x"}]', "numeric dict key");
        t.equal(desc([[1, "s", [true]]], "(isab)"), '(isab)|[[1,"s",[true]]]', "struct");
        t.equal(desc([[["a", "b"]]], "aas"), 'aas|[[["a","b"]]]', "array of arrays");
        t.equal(desc([], ""), '|[]', "empty signature, no args");
    });

    t.run("typed call — bad values throw TypeError", function () {
        function throwsType(args, sig, re) {
            try { iface.call("Describe", args, sig); }
            catch (e) { t.ok(e instanceof TypeError && re.test(e.message), sig + ": " + e.message); return; }
            t.ok(false, sig + ": did not throw");
        }
        throwsType([70000], "q", /argument 0 \('q'\)/);
        throwsType([1, 2], "i", /2 argument\(s\) for 1 type\(s\)/);
        throwsType([[300]], "ay", /\[0\]|y/);
        throwsType(["x"], "a{", /malformed/);
        throwsType([[[1, 2]]], "a(ii)", /arrays of structs are not supported/);
        throwsType(["nope"], "as", /expected an array/);
    });

    // `ay`/`as` are BasicType to Qt's demarshaller; nested in an array they
    // once sent the decoder into unbounded recursion (a segfault).
    t.run("Blobs — aay and as in a reply", function () {
        var r = iface.call("Blobs");
        t.ok(r !== undefined, "call succeeded");
        t.ok(r[0][0] instanceof ArrayBuffer, "ay element is an ArrayBuffer");
        t.equal(Array.prototype.slice.call(new Uint8Array(r[0][1])).join(","), "0,255", "bytes");
        t.equal(r[0][0].toString(), "ab", "ay as text");
        t.equal(r[1].join(","), "x,y", "as");
    });

    // Top-level y/n/q once fell through the decoder to toString().
    t.run("Small — y/n/q in a reply are numbers", function () {
        var r = iface.call("Small");
        t.ok(r !== undefined, "call succeeded");
        t.ok(typeof r[0] === "number" && r[0] === 200, "y (got " + JSON.stringify(r[0]) + ")");
        t.ok(typeof r[1] === "number" && r[1] === -5, "n (got " + JSON.stringify(r[1]) + ")");
        t.ok(typeof r[2] === "number" && r[2] === 65000, "q (got " + JSON.stringify(r[2]) + ")");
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
