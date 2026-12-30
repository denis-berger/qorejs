#!/usr/bin/env bash
# requires: dbus
# lib/bluez-advertisement.js, bluez-gatt.js and bluez-agent.js against a stand-in
# bluetoothd (tests/helpers/fake-bluez.py) on a private bus: refused and overlapping
# registrations, and what a handler's answer means (plans/030-global-review.md,
# R6-11 to R6-16).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
LIB="$(realpath "${QOREJS_LIB:-../lib}")"
if [ ! -d "$(dirname "$BIN")/qml/Qore/DBus" ] || ! command -v dbus-run-session >/dev/null \
   || ! command -v gdbus >/dev/null || ! python3 -c 'import dbus, gi' 2>/dev/null; then
    echo "SKIP: no Qore.DBus plugin, dbus-run-session, gdbus or python3-dbus"; exit 0
fi
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
export BIN LIB tmp FAKE="$PWD/helpers/fake-bluez.py"
fail=0

cat >"$tmp/common.js" <<'JS'
var D = require("qore:dbus");
var LIB = Sys.getenv("LIB") + "/";
var fake = new D.QDBusInterface("org.bluez", "/org/bluez", "io.qorejs.FakeBluez", "system");
module.exports = {
    lib: function (name) { return require(LIB + name); },
    registered: function () { return fake.call("Registered")[0].length; },
    connect: function () { fake.call("Connect"); },
    say: function () { console.log.apply(console, arguments); },
    after: function (ms) { return new Promise(function (r) { setTimeout(r, ms); }); },
    end: function (e) { if (e) console.log("FAILED: " + e); exit(e ? 1 : 0); },
    // A call from another process, answered with "ok" or the error's name.
    call: function (path, member, args) {
        var me = new D.DBusConnection("system").baseService();
        return new Promise(function (resolve) {
            var p = new QProcess();
            p.finished.connect(function (code) {
                resolve(code === 0 ? "ok" : (/org\.bluez\.Error\.\w+|io\.qorejs\.[\w.]+/
                                             .exec(p.readAllStandardError().toString()) || ["?"])[0]);
            });
            // Not dbus-send: the one of dbus 1.14 (Ubuntu 24.04) takes no variant in a dict.
            p.start("gdbus", ["call", "--system", "--timeout", "5", "--dest", me, "--object-path", path,
                              "--method", "org.bluez.GattCharacteristic1." + member].concat(args || []));
        });
    }
};
JS

run() {     # run <name> <fake-bluez options> <expected output>, the script on stdin
    { echo 'var T = require("./common"), say = T.say;'; cat; } >"$tmp/$1.js"
    printf '%s\n' "$3" >"$tmp/$1.want"
    (
        timeout 20 dbus-run-session -- bash -c '
            export DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS
            coproc FAKE_BLUEZ { exec python3 "$FAKE" '"$2"'; }
            while read -r line <&"${FAKE_BLUEZ[0]}"; do [ "$line" = READY ] && break; done
            exec 3<&"${FAKE_BLUEZ[0]}"; cat <&3 >/dev/null &
            timeout 12 "$BIN" "$tmp/'"$1"'.js"; rc=$?
            kill "$FAKE_BLUEZ_PID"; exit $rc' >"$tmp/$1.out" 2>"$tmp/$1.err"
        rc=$?
        [ $rc = 0 ] && cmp -s "$tmp/$1.out" "$tmp/$1.want" ||
            { echo "FAIL: $1 (exit code $rc)"; diff "$tmp/$1.want" "$tmp/$1.out"; head -5 "$tmp/$1.err"; } >"$tmp/$1.fail"
    ) &
}

# A refused advertisement no longer keeps the script (it ends by itself here).
run refused "--refuse" "rejected org.bluez.Error.Failed RegisterAdvertisement: Failed to register
again: LEAdvertisement: already released" <<'JS'
var a = new (T.lib("bluez-advertisement").LEAdvertisement)({ Type: "broadcast" });
a.register().then(null, function (e) {
    say("rejected", e.dbusError, e.message);
    return a.register();
}).then(null, function (e) { say("again:", e.message); });
JS

run advertisement "--answer-delay 0.1" "kept 100
registered true
unregistered 0 false" <<'JS'
var a = new (T.lib("bluez-advertisement").LEAdvertisement)({ Type: "broadcast", MinInterval: 100, MaxInterval: 100 });
try { a.update({ MinInterval: 200, MaxInterval: "x" }); } catch (e) { say("kept", a._values.MinInterval); }
a.register().then(function () { say("registered", a.registered); });
a.unregister().then(function () { say("unregistered", T.registered(), a.registered); }).then(T.end, T.end);
JS

# Two register() at once are one registration and one subscription.
run gatt "--answer-delay 0.1" "descriptor refused
first ok
second ok
registered 1
connections 1
gone 0" <<'JS'
var app = new (T.lib("bluez-gatt").GattApplication)(), n = 0;
var c = app.addService({ UUID: "fff0" }).addCharacteristic({ UUID: "fff1", Flags: ["notify"] });
app.onConnection = function () { n++; };
app.register().then(function () { say("first ok"); }, function (e) { say("first", e.message); });
try { c.addDescriptor({ UUID: "2901", Flags: ["read"] }); say("descriptor taken"); }
catch (e) { say("descriptor refused"); }
app.register().then(function () { say("second ok"); }, function (e) { say("second", e.message); })
.then(function () { say("registered", T.registered()); T.connect(); return T.after(150); })
.then(function () { say("connections", n); return app.unregister(); })
.then(function () { say("gone", T.registered()); }).then(T.end, T.end);
JS
run notify "" "throws: io.qorejs.Error.JsError notifying false
returns an error: org.bluez.Error.NotPermitted notifying false
starts: ok notifying true
unregister: notifying false stops 1
registered again: ok starts 4
prepare-authorize: ok value 9
write: ok value 1,2" <<'JS'
var gatt = T.lib("bluez-gatt"), app = new gatt.GattApplication(), starts = 0, stops = 0;
var c = app.addService({ UUID: "fff0" }).addCharacteristic({
    UUID: "fff1", Flags: ["notify", "write"], Value: [9],
    StartNotify: function () {
        starts++;
        if (starts === 1) throw new Error("not now");
        if (starts === 2) return gatt.error("NotPermitted");
    },
    StopNotify: function () { stops++; }
});
function start(label) {
    return T.call(c.path, "StartNotify").then(function (r) { say(label + ":", r, "notifying", c.notifying); });
}
function write(label, options) {
    return T.call(c.path, "WriteValue", ["[byte 1, 2]", options]).then(function (r) {
        say(label + ":", r, "value", String(new Uint8Array(c.value())));
    });
}
app.register().then(function () { return start("throws"); })
.then(function () { return start("returns an error"); })
.then(function () { return start("starts"); })
.then(function () { return app.unregister(); })
.then(function () { say("unregister: notifying", c.notifying, "stops", stops); return app.register(); })
.then(function () { return T.call(c.path, "StartNotify"); })
.then(function (r) { say("registered again:", r, "starts", starts); return write("prepare-authorize", "{'prepare-authorize': <true>}"); })
.then(function () { return write("write", "{'offset': <uint16 0>}"); }).then(T.end, T.end);
JS

# A tree that cannot be exported leaves nothing behind: the script ends by itself.
run tree "" "rejected true
exported false
not a byte value: 4
239,191,189,97" <<'JS'
var app = new (T.lib("bluez-gatt").GattApplication)();
var svc = app.addService({ UUID: "fff0" }), n = 0;
svc.addCharacteristic({ UUID: "fff1", Flags: "read" });
[[300], [-1], [1.5], ["x"]].forEach(function (v) {
    try { svc.addCharacteristic({ UUID: "fff2", Flags: ["read"], Value: v }); }
    catch (e) { if (/is not a byte value/.test(e)) n++; }
});
app.register().then(null, function (e) {
    say("rejected", e instanceof TypeError);
    say("exported", !!app._root);
    say("not a byte value:", n);
    say(String(T.lib("bluez-common").utf8("\ud800a")));
});
JS

run agent "--answer-delay 0.1" "true accepted
false org.bluez.Error.Rejected
null org.bluez.Error.Rejected
0 org.bluez.Error.Rejected
\"\" org.bluez.Error.Rejected
\"no\" org.bluez.Error.Rejected
undefined org.bluez.Error.Rejected
first ok
second ok
unregistered 0 false" <<'JS'
var Agent = T.lib("bluez-agent").Agent;
[true, false, null, 0, "", "no", undefined].forEach(function (v) {
    var a = new Agent({ RequestConfirmation: function () { return v; } }), answer;
    a._methods().RequestConfirmation.call("/d", 1, {
        resolve: function (r) { answer = r ? r.__dbusError : "accepted"; },
        reject: function (name) { answer = name; }
    });
    say(JSON.stringify(v) || "undefined", answer);
});
var a = new Agent({});
a.register({ default: true }).then(function () { say("first ok"); }, function (e) { say("first", e.message); });
a.register().then(function () { say("second ok"); }, function (e) { say("second", e.message); });
a.unregister().then(function () { say("unregistered", T.registered(), a._registered); }).then(T.end, T.end);
JS
wait
cat "$tmp"/*.fail 2>/dev/null && fail=1
[ $fail = 0 ] && echo "ok: lib/bluez-*.js against a stand-in bluetoothd"
exit $fail
