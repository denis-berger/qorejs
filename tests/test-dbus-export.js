#!/usr/bin/env qorejs
// requires: dbus
// Service-side D-Bus export test: the qorejs process EXPORTS an object and
// an out-of-process Python client (tests/helpers/dbus-client.py) calls it —
// the inverse of test-dbus-roundtrip.js. Covers both faces: the imperative
// JS descriptor (DBusConnection.exportObject) and the declarative QML one
// (fixtures/dbus-export.qml, DBusObject/DBusMethod).

var t = require("../lib/test");

var SERVICE   = "io.qorejs.ExportTest";
var OBJ_PATH  = "/io/qorejs/ExportTest";
var INTERFACE = "io.qorejs.ExportTest";
var CLIENT    = __dirname + "/helpers/dbus-client.py";
var FIXTURE   = __dirname + "/fixtures/dbus-export.qml";

var { DBusConnection } = require("qore:dbus");

var bus = new DBusConnection("session");

// A previous/parallel run holding the name would make everything below lie.
if (!bus.registerService(SERVICE)) {
    console.log("SKIP: " + SERVICE + " already taken on the session bus");
    exit(0);
}

var obj = bus.exportObject(OBJ_PATH, {
    interface: INTERFACE,
    methods: {
        Ping:        { call() {} },
        Add:         { in: "uu", out: "u", call(a, b) { return a + b; } },
        Name:        { out: "s", call() { return "qorejs"; } },
        Device:      { in: "o", out: "o", call(p) { return p; } },
        VariantEcho: { in: "v", out: "v", call(v) { return v; } },
        Fail:        { call() { return { __dbusError: "io.qorejs.Error.Rejected",
                                        message: "nope" }; } },
        Boom:        { call() { throw new Error("boom"); } }
    }
});

t.run("local handle", function () {
    t.ok(obj !== undefined,      "exportObject returned a handle");
    t.equal(obj.path, OBJ_PATH,  "path");
    t.equal(obj.interfaceName, INTERFACE, "interfaceName");
    t.ok(obj.isRegistered(),     "isRegistered()");
});

t.run("descriptor validation rejects container signatures", function () {
    var threw = false;
    try {
        bus.exportObject("/io/qorejs/BadPath", {
            interface: "io.qorejs.Bad",
            methods: { M: { in: "as", call() {} } }
        });
    } catch (e) {
        threw = true;
        t.ok(String(e).indexOf("arrays") !== -1, "message names the limitation");
    }
    t.ok(threw, "array signature threw");
});

// ---------------------------------------------------------------------------
// Out-of-process client against the imperative export.

runClient(["main"], 9, function () {
    t.run("unregister is clean", function () {
        obj.unregister();
        t.ok(!obj.isRegistered(), "not registered after unregister()");
        var again = bus.exportObject(OBJ_PATH, {
            interface: INTERFACE,
            methods: { Ping: { call() {} } }
        });
        t.ok(again !== undefined, "same path re-exportable");
        again.unregister();
    });

    // -- declarative QML face -------------------------------------------
    var comp = Qt.createComponent(FIXTURE);
    if (comp.status !== 1) { // Component.Ready
        console.error("FAIL: fixture not ready: " + comp.errorString());
        exit(1);
    }
    var decl = comp.createObject(null);
    setTimeout(function () {
        t.run("declarative registration", function () {
            t.ok(decl !== undefined, "fixture instantiated");
            t.ok(decl.exported !== undefined, "DBusObject child present");
            t.ok(decl.exported.registered, "registered via componentComplete");
        });
        runClient(["decl"], 1, function () {
            decl.exported.unregister();
            t.run("declarative unregister", function () {
                t.ok(!decl.exported.registered, "not registered after unregister()");
            });
            decl.destroy();
            finish();
        }, "/io/qorejs/ExportTest/decl");
    }, 100); // one loop turn for componentComplete + registration
});

function runClient(extraArgs, expectPass, done, path) {
    var args = [CLIENT, SERVICE, path || OBJ_PATH, INTERFACE].concat(extraArgs);
    var client = new QProcess();
    var out = "";
    client.setProcessChannelMode(QProcess.MergedChannels);
    client.readyRead.connect(function () {
        out += client.readAllStandardOutput().toString();
    });
    var guard = setTimeout(function () {
        console.error("FAIL: python client timed out; output so far:\n" + out);
        client.kill();
        exit(1);
    }, 10000);
    client.finished.connect(function () {
        clearTimeout(guard);
        var passes = (out.match(/^PASS /gm) || []).length;
        t.run("python client (" + extraArgs.join(",") + ")", function () {
            t.equal(passes, expectPass,
                "expected " + expectPass + " PASS lines, got " + passes +
                (out ? "\n--- client output ---\n" + out : ""));
        });
        done();
    });
    client.start("python3", args);
}

function finish() {
    bus.unregisterService(SERVICE);
    t.summary();
    exit(0);
}
