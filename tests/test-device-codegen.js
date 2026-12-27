#!/usr/bin/env qorejs
// requires: httpserver
// Unit + compile coverage for the rung-5 proxy codegen (lib/device-proxy.js,
// plans/009-tui-remote.md §6.2/§6.3). Feeds a canned InterfaceDesc covering every
// type-map branch, then materializes the module and loads it — the generated
// source has to parse, not just look right (Qt 6.8's type compiler can segfault
// on malformed QML rather than report an error).
var t = require("../lib/test");
var proxy = require("../lib/device-proxy");

// One descriptor exercising: every mapped type, an enum-typed property, a
// readonly property, a QVariant property, unnamed signal/method args, and a
// method whose name collides with a property's generated setter.
var IFACE = {
    typeName: "QObject_QML_7",
    properties: [
        { name: "systemDescription", type: "QString", writable: true, constant: false, notify: "systemDescriptionChanged" },
        { name: "cpuTemperature", type: "double", writable: true, constant: false, notify: "cpuTemperatureChanged" },
        { name: "ticks", type: "int", writable: true, constant: false, notify: "ticksChanged" },
        { name: "bigCounter", type: "qlonglong", writable: true, constant: false, notify: "bigCounterChanged" },
        { name: "ledOn", type: "bool", writable: true, constant: false, notify: "ledOnChanged" },
        { name: "model", type: "QString", writable: false, constant: false, notify: "modelChanged" },
        { name: "payload", type: "QVariant", writable: true, constant: false, notify: "payloadChanged" },
        { name: "mode", type: "Qt::TimerType", writable: true, constant: false, notify: "modeChanged",
          enumType: "TimerType", values: ["PreciseTimer"], numbers: [0] }
    ],
    signals: [
        { name: "temperatureAlarm", signature: "temperatureAlarm(double)",
          args: [{ name: "temp", type: "double" }] },
        { name: "raised", signature: "raised(QString,int)",
          args: [{ name: "", type: "QString" }, { name: "", type: "int" }] },
        // An enum-typed ARGUMENT: the wire carries a plain number, so the
        // parameter must be declared `int` like an enum-typed property — a
        // `signal modeSwitched(Qt::TimerType m)` would not compile client-side,
        // where that type does not exist.
        { name: "modeSwitched", signature: "modeSwitched(Qt::TimerType)",
          args: [{ name: "m", type: "Qt::TimerType", enumType: "TimerType",
                   values: ["PreciseTimer"], numbers: [0] }] }
    ],
    methods: [
        { name: "toggleLed", returnType: "QVariant", signature: "toggleLed()", args: [] },
        { name: "echo", returnType: "QVariant", signature: "echo(QVariant,QVariant)",
          args: [{ name: "a", type: "QVariant" }, { name: "b", type: "QVariant" }] },
        // Collides with the setter that `ticks` would otherwise generate.
        { name: "setTicks", returnType: "QVariant", signature: "setTicks(QVariant)",
          args: [{ name: "n", type: "QVariant" }] }
    ],
    enums: []
};

var src = proxy.generateType("SystemInfo", IFACE, 0);
var lines = src.split("\n").map(function (l) { return l.trim(); });
function has(line) { return lines.indexOf(line) >= 0; }

t.run("metaobject types map to QML types", function () {
    t.ok(has('property string systemDescription: ""'), "QString -> string");
    t.ok(has("property real cpuTemperature: 0"), "double -> real");
    t.ok(has("property int ticks: 0"), "int -> int");
    // QML's int is 32-bit; a double is exact to 2^53, so a 64-bit int is `real`.
    t.ok(has("property real bigCounter: 0"), "qlonglong -> real");
    t.ok(has("property bool ledOn: false"), "bool -> bool");
    t.ok(has("property var payload"), "QVariant -> var, no initializer");
    t.ok(has("property int mode: 0"), "enum-typed -> int");
    t.equal(proxy.qmlType({ type: "QByteArray" }), "var", "unknown type -> var");
});

t.run("a device-readonly property is still a writable proxy property", function () {
    // The relay assigns every streamed value externally; read-only is enforced
    // device-side (the metaobject IS the ACL, §10.7).
    t.ok(/property string model: ""\s+\/\/ readonly on the device/.test(src),
         "declared writable, marked in a comment");
    t.ok(!has('function setModel(v) { Remote.setProp(0, "model", v); }'),
         "no setter for a readonly property");
});

t.run("signals keep their parameters; unnamed ones get a0/a1", function () {
    t.ok(has("signal temperatureAlarm(real temp)"), "named param kept");
    t.ok(has("signal raised(string a0, int a1)"), "moc-stripped names synthesized");
    t.ok(has("signal modeSwitched(int m)"), "an enum-typed arg is declared int");
});

t.run("methods forward through the relay", function () {
    t.ok(has('function toggleLed() { return Remote.call(0, "toggleLed", []); }'), "no args");
    t.ok(has('function echo(a, b) { return Remote.call(0, "echo", [a, b]); }'), "args forwarded");
});

t.run("writable properties get a setter, unless the name is taken", function () {
    t.ok(has('function setLedOn(v) { Remote.setProp(0, "ledOn", v); }'), "setLedOn generated");
    t.equal(proxy.setterName("ledOn"), "setLedOn", "setter naming rule");
    t.ok(!has('function setTicks(v) { Remote.setProp(0, "ticks", v); }'),
         "no setter when the device declares that method");
    t.match(src, /setTicks\(\) not generated/, "the collision is noted in the source");
});

// A QML object has ONE name space and a fixed keyword set, so a member the
// device is free to declare can still be unemittable here. Every such member is
// dropped; none of them may take the module down with it (no module, no types,
// no UI at all).
var HOSTILE = {
    typeName: "Hostile",
    properties: [
        { name: "ok", type: "int", writable: true },
        { name: "function", type: "bool", writable: false },   // QML/JS keyword
        { name: "root", type: "int", writable: false },        // the document's own id
        { name: "_hidden", type: "int", writable: false },
        { name: "objectName", type: "QString", writable: true },
        { name: "clash", type: "int", writable: false }        // also a method name, below
    ],
    signals: [
        { name: "ok", args: [] },                              // loses to the property
        { name: "blip", args: [{ name: "a1", type: "int" }, { name: "", type: "int" }] }
    ],
    methods: [
        { name: "clash", args: [] },                           // loses to the property
        { name: "setOk", args: [{ name: "v", type: "int" }] }  // beats the generated setter
    ],
    enums: []
};

t.run("unemittable members are dropped, never emitted half-formed", function () {
    var h = proxy.generateType("Hostile", HOSTILE, 0);
    t.match(h, /property int ok: 0/, "the usable property survives");
    t.ok(!/property \w+ function/.test(h), "a keyword-named property is dropped");
    t.ok(!/property int root/.test(h), "a property named after the document id is dropped");
    t.ok(!/property int _hidden/.test(h), "an underscore-prefixed property is dropped");
    t.ok(!/property string objectName/.test(h), "QObject's own property is dropped");
    // One name space: a property and a same-named signal/method cannot coexist.
    t.ok(!/signal ok\(/.test(h), "a signal losing to a property is dropped");
    t.ok(!/function clash\(/.test(h), "a method losing to a property is dropped");
    t.match(h, /function setOk\(v\) \{ return Remote\.call/, "the device's own setOk wins");
    t.ok(!/Remote\.setProp\(0, "ok"/.test(h), "so no setter is generated for `ok`");
    // A synthesized a<i> can collide with a real name: `blip(a1, <unnamed>)`.
    t.match(h, /signal blip\(int a1, int a1_\)/, "duplicate parameter names uniquified");
    t.match(h, /\/\/ dropped: signal "ok"/, "drops are recorded in the source");
});

t.run("nothing of the peer's descriptor lands in the source unchecked", function () {
    // End to end, against a hostile device: tests/tui/test-rung5-evil.sh.
    function frame(o) {
        return Object.assign({ t: "iface", id: 0, name: "Dev", iface: IFACE }, o);
    }
    t.equal(proxy.frameError(frame({})), "", "a well-formed frame passes");
    t.equal(proxy.frameError(frame({ name: undefined, id: undefined })), "", "name and id are optional");
    ["0", "0)", -1, 1.5, null, {}].forEach(function (id) {
        t.match(proxy.frameError(frame({ id: id })), /object id/, "id refused: " + JSON.stringify(id));
    });
    ["../x", "a/b", "dev", "My-dev", "Remote", "X\nY", ["Dev"], 7].forEach(function (n) {
        t.match(proxy.frameError(frame({ name: n })), /type name/, "name refused: " + JSON.stringify(n));
    });
    [null, "x", { properties: {} }, { properties: [null] }, { signals: [{ name: 1 }] },
     { methods: [{ name: "f", args: "x" }] }, { methods: [{ name: "f", args: [null] }] }]
        .forEach(function (d) {
            t.ok(proxy.frameError(frame({ iface: d })) !== "", "refused: " + JSON.stringify(d));
        });
    [null, 7, "iface"].forEach(function (f) { t.ok(proxy.frameError(f) !== "", "not a frame"); });

    // The sinks check again, for a caller that did not.
    t.throws(function () { proxy.generateType("Dev", IFACE, "0)"); }, "generateType: id");
    t.throws(function () { proxy.writeModule("/nonexistent", [{ name: "../x", source: "" }]); },
             "writeModule: name");
    var sep = proxy.generateType("Dev", { typeName: "a\u2028b", properties: [{ name: "c\u2029d" }] }, 0);
    t.ok(!/[\u2028\u2029]/.test(sep), "no line separator in a comment");
    t.equal(proxy.qmlType({ type: "constructor" }), "var", "an inherited name is not a type");
});

t.run("proxies self-register with the relay", function () {
    t.ok(has("Component.onCompleted: Remote.register(0, root)"), "registration emitted");
    t.match(src, /^import State$/m, "imports the module it lives in");
});

t.run("qmldir declares the singleton and every type", function () {
    var d = proxy.generateQmldir([{ name: "SystemInfo" }, { name: "Radio" }]);
    t.equal(d, "module State\nsingleton Remote 1.0 Remote.qml\n" +
               "SystemInfo 1.0 SystemInfo.qml\nRadio 1.0 Radio.qml\n", "qmldir text");
});

t.run("the generated module loads", function () {
    // The real check: materialize, put it on the import path and instantiate.
    // No device — the relay adopts a socket later, so an unconnected proxy is
    // simply one whose properties still hold their zero values. Both types go
    // into ONE module: `State` is a fixed module name (§10.2), so a second
    // addImportPath would only shadow the first.
    var tmp = new QTemporaryDir();
    t.ok(tmp.isValid(), "temp dir");
    proxy.writeModule(tmp.path(), [
        { name: "SystemInfo", source: src },
        { name: "Hostile", source: proxy.generateType("Hostile", HOSTILE, 1) }
    ]);
    addImportPath(tmp.path());

    var holder = tmp.path() + "/holder.qml";
    proxy.writeFile(holder,
        "import QtQml\nimport Device\n" +
        "QtObject { property var sys: SystemInfo {} ; property var relay: Remote\n" +
        "           property var hostile: Hostile {} }\n");
    var comp = Qt.createComponent("file://" + holder);
    t.equal(comp.status, 1 /* Ready */, "component compiles: " + comp.errorString());
    var obj = comp.createObject(null);
    t.ok(!!obj, "instantiates");
    t.equal(obj.sys.model, "", "zero value before any dump");
    t.equal(typeof obj.sys.toggleLed, "function", "method present");
    t.equal(typeof obj.sys.setLedOn, "function", "setter present");
    t.equal(obj.relay.connected, false, "relay singleton resolved, not connected");
    // The hostile descriptor compiles too — dropping is what keeps it loadable.
    t.equal(obj.hostile.ok, 0, "surviving property of a hostile interface");

    // The two names of the module: one set of types, one relay.
    proxy.writeFile(tmp.path() + "/both.qml",
        "import QtQml\nimport State as S\nimport Device as D\n" +
        "QtObject { property S.SystemInfo sys: D.SystemInfo {}\n" +
        "           property bool one: S.Remote === D.Remote }\n");
    comp = Qt.createComponent("file://" + tmp.path() + "/both.qml");
    t.equal(comp.status, 1, "`import State` and `import Device` together: " + comp.errorString());
    var both = comp.createObject(null);
    t.ok(both.sys, "a Device type is a State type");
    t.ok(both.one, "one Remote");
});

t.summary();
