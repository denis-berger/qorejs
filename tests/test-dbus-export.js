#!/usr/bin/env qorejs
// requires: dbus
// Service-side D-Bus export test: the qorejs process EXPORTS an object and
// an out-of-process Python client (tests/helpers/dbus-client.py) calls it —
// the inverse of test-dbus-roundtrip.js. Covers both faces: the imperative
// JS descriptor (DBusConnection.exportObject) and the declarative QML one
// (fixtures/dbus-export.qml, DBusObject/DBusMethod), plus served properties
// (Get/GetAll/Introspect/PropertiesChanged — the BlueZ LEAdvertisement1 shape),
// and delayed replies (`async: true` methods).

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

t.run("descriptor validation: containers ok, unix fds / malformed refused", function () {
    var ok1 = bus.exportObject("/io/qorejs/Containers", {
        interface: "io.qorejs.Containers",
        methods: { M: { in: "a{sv}ay", out: "a{sv}", call() { return {}; } } }
    });
    t.ok(ok1 !== undefined, "container signatures accepted");
    ok1.unregister();
    function refused(sig, needle) {
        var msg = "";
        try {
            bus.exportObject("/io/qorejs/BadPath", {
                interface: "io.qorejs.Bad", methods: { M: { in: sig, call() {} } }
            });
        } catch (e) { msg = String(e); }
        t.ok(msg.indexOf(needle) !== -1, "'" + sig + "' refused (" + msg + ")");
    }
    refused("h", "unix fds");
    refused("a{s", "malformed");
});

t.run("property descriptor validation", function () {
    function rejects(props, needle, what) {
        var msg = "";
        try {
            bus.exportObject("/io/qorejs/BadProps", { interface: "io.qorejs.Bad",
                                                     properties: props });
        } catch (e) { msg = String(e); }
        t.ok(msg.indexOf(needle) !== -1, what + " (" + msg + ")");
    }
    rejects({ P: { type: "ss", value: "x" } }, "ONE complete", "two types refused");
    rejects({ P: { type: "s" } }, "'get'", "neither get nor value refused");
    rejects({ P: { type: "q", value: "x" } }, "value", "mistyped constant refused");
    rejects({ P: { type: "a(ii)", value: [] } }, "metatype", "array of structs refused");
});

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
            propsStage();
        }, "/io/qorejs/ExportTest/decl");
    }, 100); // one loop turn for componentComplete + registration
});

// -- served properties --------------------------------------------------------
function propsStage() {
    var count = 0, power = 7;
    var props = bus.exportObject(OBJ_PATH + "/props", {
        interface: INTERFACE,
        properties: {
            Type:             { type: "s", value: "broadcast" },
            Count:            { type: "q", get() { return count; } },
            Uuids:            { type: "as", value: ["180d", "fff0"] },
            ManufacturerData: { type: "a{qv}",
                                get() { return { 65535: new Uint8Array([1, 2, 3]).buffer }; } },
            Flag:             { type: "b", value: true },
            // Writable: a peer reports back (BlueZ writes the chosen TxPower).
            Power:            { type: "n", get() { return power; },
                                set(v) { power = v; } }
        },
        methods: {
            // Bump changes a getter-backed value and announces it the way a
            // BlueZ advertisement refresh is driven.
            Bump: { call() { count++; props.propertiesChanged(["Count"]); } }
        }
    });
    t.run("properties export", function () {
        t.ok(props.isRegistered(), "registered");
        var threw = false;
        try { props.propertiesChanged(["Nope"]); } catch (e) { threw = true; }
        t.ok(threw, "propertiesChanged with an unknown name throws");
    });
    runClient(["props"], 13, function () {
        t.run("properties side effects", function () {
            t.equal(count, 1, "Bump ran once");
            t.equal(power, -5, "peer's Set reached the JS setter as a number");
        });
        props.unregister();
        treeStage();
    }, OBJ_PATH + "/props");
}

// -- container methods + ObjectManager tree (the BlueZ GATT application shape) --
function treeStage() {
    var ROOT = OBJ_PATH + "/app";
    var lastOpts = null, written = null;
    var root = bus.exportObject(ROOT, { objectManager: true });
    var svc = bus.exportObject(ROOT + "/service0", {
        interface: "org.bluez.GattService1",
        properties: { UUID: { type: "s", value: "0000fff0-0000-1000-8000-00805f9b34fb" },
                      Primary: { type: "b", value: true } }
    });
    var chr = bus.exportObject(ROOT + "/service0/char0", {
        interface: "org.bluez.GattCharacteristic1",
        properties: { UUID: { type: "s", value: "0000fff1-0000-1000-8000-00805f9b34fb" },
                      Service: { type: "o", value: ROOT + "/service0" },
                      Flags: { type: "as", value: ["read", "write"] } },
        methods: {
            ReadValue:  { in: "a{sv}", out: "ay",
                          call(opts) { lastOpts = opts; return new Uint8Array([7, 8]).buffer; } },
            WriteValue: { in: "aya{sv}", call(v, opts) { written = v; } }
        }
    });
    var outside = bus.exportObject(OBJ_PATH + "/appx", {   // prefix sibling: not below ROOT
        interface: INTERFACE, properties: { X: { type: "s", value: "no" } }
    });
    runClient(["tree"], 6, function () {
        t.run("container method args reached JS", function () {
            t.ok(lastOpts !== null && lastOpts.offset === 2, "a{sv} options decoded (offset " +
                 (lastOpts && lastOpts.offset) + ")");
            t.equal(lastOpts && lastOpts.device, "/org/bluez/hci0/dev_AA", "o inside a{sv}");
            t.ok(written instanceof ArrayBuffer && new Uint8Array(written)[1] === 2,
                 "ay argument arrived as an ArrayBuffer");
        });
        [root, svc, chr, outside].forEach(function (o) { o.unregister(); });
        asyncStage();
    }, ROOT);
}

// -- delayed replies: `async: true` methods answer through a reply handle -----
function asyncStage() {
    var twice = null, dropped = false;
    var later = function (fn) { setTimeout(fn, 50); };
    var obj = bus.exportObject(OBJ_PATH + "/async", {
        interface: INTERFACE,
        methods: {
            Later:      { in: "u", out: "u", async: true,
                          call(n, reply) { later(function () { reply.resolve(n * 2); }); } },
            ViaPromise: { in: "u", out: "u", async: true,
                          call(n, reply) {
                              new Promise(function (r) { later(function () { r(n + 1); }); })
                                  .then(function (v) { reply.resolve(v); });
                          } },
            Pair:       { out: "su", async: true,
                          call(reply) { later(function () { reply.resolve(["a", 7]); }); } },
            LaterFail:  { async: true,
                          call(reply) { later(function () {
                              reply.reject("io.qorejs.Error.Rejected", "later nope"); }); } },
            ErrorObject: { out: "u", async: true,
                           call(reply) { reply.resolve({ __dbusError: "org.bluez.Error.Canceled" }); } },
            BadValue:   { out: "u", async: true,
                          call(reply) { later(function () { reply.resolve("x"); }); } },
            Twice:      { out: "u", async: true,
                          call(reply) { reply.resolve(1); reply.resolve(2);
                                        reply.reject("io.qorejs.Error.Late"); twice = reply; } },
            Throws:     { async: true, call(reply) { throw new Error("sync boom"); } },
            // Never answered and not kept: GC destroys the handle -> NoReply.
            Dropped:    { async: true, call(reply) { dropped = true; later(gc); } }
        }
    });
    t.run("async method validation", function () {
        var msg = "";
        try {
            bus.exportObject("/io/qorejs/BadAsync", { interface: "io.qorejs.Bad",
                methods: { M: { async: "yes", call() {} } } });
        } catch (e) { msg = String(e); }
        t.ok(msg.indexOf("'async' must be a boolean") !== -1, "non-boolean async refused (" + msg + ")");
    });
    runClient(["async"], 9, function () {
        t.run("async side effects", function () {
            t.ok(twice !== null && twice.answered, "handle reports answered");
            t.ok(dropped, "dropped handler ran");
        });
        obj.unregister();
        subscribeStage();
    }, OBJ_PATH + "/async");
}

// -- wildcard subscription: any path, our own signal comes back --------------
function subscribeStage() {
    var got = [];
    var sub = bus.subscribe("", "", "org.freedesktop.DBus.Properties", "PropertiesChanged",
                            function (args, path) { got.push([path, args[0], args[1]]); });
    var a = bus.exportObject(OBJ_PATH + "/sigA", {
        interface: INTERFACE, properties: { N: { type: "u", value: 1 } } });
    var b = bus.exportObject(OBJ_PATH + "/sigB", {
        interface: INTERFACE, properties: { N: { type: "u", value: 2 } } });
    a.propertiesChanged();
    b.propertiesChanged();
    setTimeout(function () {
        sub.unsubscribe();
        a.propertiesChanged();          // after unsubscribe: must not arrive
        setTimeout(function () {
            t.run("wildcard subscribe", function () {
                t.ok(sub !== null, "subscribe returned a handle");
                var paths = got.map(function (g) { return g[0]; });
                t.equal(paths.join(","), OBJ_PATH + "/sigA," + OBJ_PATH + "/sigB",
                        "both objects' signals, in order, with their path");
                t.equal(got[1] && got[1][2].N, 2, "decoded changed props");
            });
            a.unregister(); b.unregister();
            finish();
        }, 300);
    }, 300);
}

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
