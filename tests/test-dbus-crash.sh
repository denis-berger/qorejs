#!/usr/bin/env bash
# Nothing a peer sends and no value a script passes on may end the process
# (plans/030-global-review.md, R6-1 and R6-2):
#   - a method of a QML DBusObject, called with an argument, in a document that never
#     ran require('qore:dbus'), under qorejs and under qoreml
#   - the host after, and next to, a Session that used qore:dbus
#   - a value without a D-Bus form inside a dict, and an invalid name: libdbus aborts
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
ROOT="$(dirname "$BIN")"
if [ ! -d "$ROOT/qml/Qore/DBus" ] || ! command -v dbus-run-session >/dev/null; then
    echo "SKIP: no Qore.DBus plugin or no dbus-run-session"; exit 0
fi
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
export BIN tmp
fail=0

check() {   # check <name> <expected output> <command>
    timeout 20 dbus-run-session -- bash -c "$3" >"$tmp/$1.out" 2>&1; local rc=$?
    { [ $rc = 0 ] && [ "$(cat "$tmp/$1.out")" = "$2" ]; } \
        || { echo "FAIL: $1: exit code $rc, expected: $2"; head -8 "$tmp/$1.out"; } >"$tmp/$1.fail"
}

# The served object, and a client that asks until the service is there.
cat >"$tmp/door.qml" <<'QML'
import QtQml
import Qore.DBus
DBusConnection {
    id: bus
    property Timer guard: Timer { interval: 10000; running: true; onTriggered: Qt.exit(3) }
    property Timer bye: Timer { interval: 50; onTriggered: Qt.exit(0) }
    DBusObject {
        path: "/door"; interfaceName: "io.qorejs.Door"
        DBusMethod {
            name: "Hello"; inSignature: "sa{sv}"; outSignature: "s"
            call: function (who, opts) { bus.bye.start(); return who + " " + opts.n }
        }
    }
    Component.onCompleted: registerService("io.qorejs.Door")
}
QML
cat >"$tmp/client.js" <<'JS'
var D = require("qore:dbus");
var bus = new D.QDBusInterface("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus");
var iv = setInterval(function () {
    if (!bus.call("NameHasOwner", ["io.qorejs.Door"])[0]) return;
    clearInterval(iv);
    var door = new D.QDBusInterface("io.qorejs.Door", "/door", "io.qorejs.Door");
    door.callAsync("Hello", ["hello", { n: 3 }], function (r, err) {
        console.log(err || r[0]);
        exit(0);
    });
}, 20);
JS
cat >"$tmp/session.js" <<'JS'
var D = require("qore:dbus");
var bus = new D.QDBusInterface("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus");
var s = new Session();
s.evaluate('require("qore:dbus").DBusConnection.name');
var r = bus.call("ListNames");
console.log("next to a session:", r.length, r[0].length > 0);
bus.callAsync("ListNames", [], function (r, err) {
    console.log("async:", r.length, err === "");
    s.destroy();
    setTimeout(function () {
        for (var i = 0, junk = []; i < 1000; i++) junk.push({ a: i });
        console.log("after it:", bus.call("ListNames").length);
        try { new D.DBusConnection().subscribe("", "", "x.y", "S", 5); }
        catch (e) { console.log(e.name); }
        exit(0);
    }, 50);
});
setTimeout(function () { console.log("no answer"); exit(1); }, 5000);
JS
cat >"$tmp/values.js" <<'JS'
var D = require("qore:dbus"), t = require(argv[1] + "/../lib/test");
var self = new D.DBusConnection();
var bus = new D.QDBusInterface("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus");
function refuses(what, re, args, sig) {
    [1, 2].forEach(function (way) {
        var msg = "no throw";
        try {
            if (way === 1) bus.call("GetNameOwner", args, sig);
            else bus.callAsync("GetNameOwner", args, function () {}, sig);
        } catch (e) { msg = e.name + ": " + e.message; }
        t.ok(/^TypeError/.test(msg) && re.test(msg), what + ": " + msg.slice(0, 120));
    });
}
t.run("no signature", function () {
    refuses("null in a dict", /key 'a': null/, [{ a: null }]);
    refuses("function in a dict", /key 'f': a function/, [{ f: function () {} }]);
    refuses("undefined in an array in a dict", /key 'a': \[1\]: undefined/, [{ a: [1, undefined] }]);
    refuses("regular expression", /no D-Bus form/, [{ a: /x/ }]);
    var ring = {}; ring.ring = ring;
    refuses("ring", /nested too deeply/, [ring]);
    var deep = 1;
    for (var i = 0; i < 22; i++) deep = { a: deep };
    refuses("22 dicts", /nested too deeply/, [deep]);
});
t.run("the deepest message the bus takes", function () {
    var objects = 1, arrays = 1;
    for (var i = 0; i < 21; i++) objects = { a: objects };
    for (i = 0; i < 32; i++) arrays = [arrays];
    // 64 levels, two for each struct in a variant.
    var structs = 1;
    for (i = 0; i < 31; i++) structs = new D.QDBusVariant([structs], "(v)");
    [[objects], [arrays], [objects, "a{sv}"], [arrays, "av"], [[structs], "(v)"]].forEach(function (a) {
        bus.call("GetNameOwner", [a[0]], a[1]);
        t.ok(/wrong args/.test(bus.lastError()), bus.lastError().trim());
    });
    var msg = "";
    try { bus.call("GetNameOwner", [[new D.QDBusVariant([structs], "(v)")]], "(v)"); } catch (e) { msg = e.message; }
    t.ok(/nested too deeply/.test(msg), "one more: " + msg);
    t.ok(self.isConnected(), "still connected");
});
t.run("with a signature", function () {
    var o = self.exportObject("/crash", { interface: "a.b", signals: { S: "v", D: "a{sv}", G: "g" } });
    var loop = {}; loop.loop = loop;
    [["S", [loop], /nested too deeply/], ["D", [{ a: null }], /key 'a': null/], ["S", [undefined], /undefined/],
     ["G", ["("], /signature/], ["S x", [1], /no signal/]].forEach(function (a) {
        var msg = "";
        try { o.emitSignal(a[0], a[1]); } catch (e) { msg = e.message; }
        t.ok(a[2].test(msg), "signal " + a[0] + ": " + msg);
    });
    o.unregister();
    refuses("null in a{sv}", /key 'b'/, [{ a: "x", b: null }], "a{sv}");
    refuses("second dict of aa{sv}", /\[1\]: key 'b'/, [[{ a: 1 }, { b: undefined }]], "aa{sv}");
    refuses("object path as a key", /not a valid D-Bus object path/, [{ "/\u00fc": 1 }], "a{ov}");
    refuses("variant as a key", /malformed/, [{ a: "x" }], "a{vs}");
    refuses("array as a key", /malformed/, [{ a: "x" }], "a{ays}");
    refuses("dict entry outside an array", /malformed/, [["a", "x"]], "(s{sv})");
    refuses("null in a typed value", /key 'a': key 'b': null/, [{ a: new D.QDBusVariant({ b: null }, "a{sv}") }], "a{sv}");
    // A variant brings its own type, so the signature does not limit the depth.
    var ring = {}; ring.ring = new D.QDBusVariant(ring, "a{sv}");
    refuses("ring of typed values", /nested too deeply/, [ring], "a{sv}");
    refuses("the same without a signature", /nested too deeply/, [ring]);
    var self1 = []; self1.push(new D.QDBusVariant(self1));
    refuses("ring of values without a type", /nested too deeply/, [self1], "av");
});
t.run("invalid names", function () {
    [["bad name", "/x", "a.b"], ["a.b", "x", "a.b"], ["a.b", "/\u00fc", "a.b"], ["a.b", "/x", "b"]].forEach(function (a) {
        var i = new D.QDBusInterface(a[0], a[1], a[2]);
        t.ok(!i.isValid() && /not a valid/.test(i.lastError()), i.lastError());
        t.equal(i.call("M"), undefined, "call() does nothing");
        t.equal(i.subscribe("S", function () {}), false, "nor does subscribe()");
    });
    var msg = "";
    try { bus.call("a b"); } catch (e) { msg = e.message; }
    t.ok(/not a valid D-Bus method name/.test(msg), msg);
    // Qt cuts a method name at the first dot, but only for call().
    t.equal(bus.call("GetId.x").length, 1, "a dot in a method name");
    bus.callAsync("GetId.x", [], function () {});
    t.ok(new D.QDBusInterface(self.baseService(), "/x", "a.b").isValid(), "a unique name is one");
    t.ok(new D.QDBusInterface("org.a-b_c", "/", "a.b").lastError().indexOf("not a valid") < 0, "so is org.a-b_c");
});
t.run("a property that cannot be sent", function () {
    var o = self.exportObject("/x", { interface: "a.b", properties: {
        Info: { type: "a{sv}", get: function () { return { serial: null }; } } } });
    var p = new D.QDBusInterface(self.baseService(), "/x", "org.freedesktop.DBus.Properties");
    t.equal(p.call("GetAll", ["a.b"]), undefined, "a peer's GetAll is an error");
    t.ok(/key 'serial'/.test(p.lastError()), p.lastError());
    o.unregister();
});
new D.QDBusInterface("bad name", "/x", "a.b").callAsync("M", [], function (r, err) {
    t.run("callAsync on an invalid name", function () { t.ok(/not a valid/.test(err), "reports it: " + err); });
    t.summary();
    exit(0);
});
JS

check qorejs  "hello 3" '"$BIN" "$tmp/door.qml" & p=$!; "$BIN" "$tmp/client.js"; wait $p' &
check qoreml  "hello 3" 'QML_IMPORT_PATH="$(dirname "$BIN")/qml" "$(dirname "$BIN")/qoreml" "$tmp/door.qml" & p=$!; "$BIN" "$tmp/client.js"; wait $p' &
check session "next to a session: 1 true
async: 1 true
after it: 1
TypeError" '"$BIN" "$tmp/session.js"' &
check values "" "\"\$BIN\" \"\$tmp/values.js\" \"$PWD\" >\"\$tmp/values.log\" 2>&1 || { rc=\$?; tail -15 \"\$tmp/values.log\"; exit \$rc; }" &
wait
cat "$tmp"/*.fail 2>/dev/null && fail=1

[ $fail = 0 ] && echo "ok: D-Bus cannot end the process"
exit $fail
