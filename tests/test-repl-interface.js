// tests/test-repl-interface.js — Repl::interfaceOf (the InterfaceDesc reflector)
// `repl` is a global in script mode (lib/qore-runtime/runtime-setup.cpp), so the
// descriptor the tui-remote rung-5 seam ships on the wire (plans/009-tui-remote.md
// §7) is unit-testable without a server. interfaceOf() returns
// { typeName, properties, signals, methods, enums } — arrays, declaration order.

var t = require("../lib/test");

function byName(arr, n) {
    for (var i = 0; i < arr.length; ++i)
        if (arr[i].name === n) return arr[i];
    return null;
}
function names(arr) { return arr.map(function (x) { return x.name; }); }
function has(arr, n) { return names(arr).indexOf(n) >= 0; }

// The device the POC serves — a QML-authored QtObject whose properties/signal/
// functions become a real QMetaObject (§5.2). Loaded the same way --serve-state
// loads it, so the test reflects exactly what the wire carries.
var dev = (function () {
    var abs = new QDir(__dirname + "/../examples/device/device.qml").absolutePath();
    var c = Qt.createComponent("file://" + abs);
    var o = c.createObject(null);
    if (!o) throw new Error("cannot load device.qml: " + c.errorString());
    return o;
})();
var iface = repl.interfaceOf(dev);

t.run("QML type: properties carry metaobject types, not cli field types", function () {
    var d = byName(iface.properties, "systemDescription");
    t.ok(d, "systemDescription reflected");
    t.equal(d.type, "QString", "raw metaobject type name, not 'string'");
    t.equal(d.writable, true);
    t.equal(byName(iface.properties, "cpuTemperature").type, "double");
    t.equal(byName(iface.properties, "ledOn").type, "bool");
    // `property var _tick: Timer {}` — an object-valued property is reported as
    // QVariant, which is how a serving host knows not to stream it.
    t.equal(byName(iface.properties, "_tick").type, "QVariant");
});

t.run("QML type: notify + writable reflect the declaration", function () {
    t.equal(byName(iface.properties, "cpuTemperature").notify, "cpuTemperatureChanged");
    // `readonly property string model` — the metaobject IS the ACL (§10.7).
    t.equal(byName(iface.properties, "model").writable, false, "readonly prop is not writable");
    t.equal(byName(iface.properties, "ledOn").writable, true);
    // No CONSTANT here: every QML property gets a change signal.
    t.equal(byName(iface.properties, "model").constant, false);
});

t.run("signals exclude property NOTIFY signals", function () {
    t.equal(iface.signals.length, 1, "only the declared signal");
    var s = iface.signals[0];
    t.equal(s.name, "temperatureAlarm");
    t.equal(s.signature, "temperatureAlarm(double)");
    t.equal(s.args.length, 1);
    t.equal(s.args[0].name, "temp", "QML keeps parameter names");
    t.equal(s.args[0].type, "double");
    t.ok(!has(iface.signals, "cpuTemperatureChanged"),
         "a property's NOTIFY is implied by properties[].notify, never listed twice");
});

t.run("methods list the QML functions, not the signals", function () {
    // `_secret` is here on purpose: interfaceOf is RAW introspection of the
    // metaobject. The leading-underscore convention is a PUBLISHING policy the
    // device host applies to the projection it puts on the wire
    // (app/qorejs/serve-state-host.js), not something the descriptor decides —
    // an embedder using interfaceOf for something else may well want it.
    t.deepEqual(names(iface.methods).sort(),
                ["_secret", "boom", "echo", "getLed", "toggleLed"]);
    var e = byName(iface.methods, "echo");
    t.equal(e.args.length, 2);
    t.equal(e.args[0].name, "a");
    // QML function params/returns are QVariant-typed (§5.2) — the reason the
    // wire format has to be self-describing.
    t.equal(e.args[0].type, "QVariant");
    t.equal(e.returnType, "QVariant");
    t.equal(e.signature, "echo(QVariant,QVariant)");
    t.ok(!has(iface.methods, "temperatureAlarm"), "signals are not methods");
});

t.run("declared-only by default; includeInherited opts into the base surface", function () {
    t.ok(!has(iface.properties, "objectName"), "no inherited QObject property");
    t.ok(!has(iface.methods, "deleteLater"), "no inherited QObject slot");
    t.ok(!has(iface.signals, "destroyed"), "no inherited QObject signal");
    var all = repl.interfaceOf(dev, true);
    t.ok(has(all.properties, "objectName"), "inherited property surfaces");
    t.ok(has(all.methods, "deleteLater"), "inherited slot surfaces");
    t.ok(has(all.properties, "cpuTemperature"), "own members still there");
});

t.run("C++ wrapper: inherited walk surfaces the base class surface", function () {
    var ti = repl.interfaceOf(new QTimer(), true);
    t.equal(ti.typeName, "JsTimer", "className of the wrapper");
    t.ok(has(ti.properties, "interval"), "inherited QTimer property");
    t.equal(byName(ti.properties, "remainingTime").writable, false, "read-only Q_PROPERTY");
    t.ok(has(ti.methods, "start"), "inherited-through-the-wrapper method");
    // moc drops parameter names for C++, so a name may be "" — types stay.
    var st = byName(ti.methods, "start");
    t.ok(st.args.length === 0 || typeof st.args[0].name === "string",
         "arg names are strings even when moc dropped them");
});

t.run("enum-typed property carries its keys; standalone enums are walked", function () {
    var ti = repl.interfaceOf(new QTimer(), true);
    var tt = byName(ti.properties, "timerType");
    t.equal(tt.type, "Qt::TimerType", "raw type name");
    t.equal(tt.enumType, "TimerType");
    t.ok(tt.values.indexOf("PreciseTimer") >= 0, "enum keys");
    t.equal(tt.numbers.length, tt.values.length, "parallel int array");

    // QProcess declares its own Q_ENUMs, so they land in the `enums` walk —
    // the one walk that existed nowhere before interfaceOf.
    var pi = repl.interfaceOf(new QProcess(), true);
    var pe = byName(pi.enums, "ProcessState");
    t.ok(pe, "ProcessState enumerator");
    t.ok(pe.values.indexOf("Running") >= 0);
    t.equal(pe.numbers.length, pe.values.length);
    t.equal(pe.scoped, false);
    t.equal(pe.flag, false);
});

t.run("non-Qt value yields the empty descriptor", function () {
    var e = repl.interfaceOf({ a: 1 });
    t.equal(e.typeName, "");
    t.equal(e.properties.length, 0);
    t.equal(e.signals.length, 0);
    t.equal(e.methods.length, 0);
    t.equal(e.enums.length, 0);
});

t.run("descriptor is JSON-serializable (it rides the wire)", function () {
    var s = JSON.stringify(iface);
    t.ok(s.length > 0);
    var back = JSON.parse(s);
    t.equal(back.properties.length, iface.properties.length);
    t.equal(JSON.stringify(repl.interfaceOf(dev)), s, "stable across calls (hashable)");
});

t.summary();
