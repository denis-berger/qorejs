#!/usr/bin/env bash
# Nothing a script does to a live object, and no call from the bus, may end the process
# (plans/030-global-review.md, R7-1 to R7-3):
#   - a service or characteristic of a registered GattServer that is destroyed, and
#     one pushed into the list by a script
#   - a GATT call with other argument types than BlueZ sends
#   - a J-Link data handler that asks for another channel
#   - an LePhy handler that changes the adapter while read() waits
# test-jlink.js checks J-Link without a library, this one with a stand-in for it.
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
HELPERS="$PWD/helpers"
QML="$(dirname "$BIN")/qml/Qore"
CC="$(command -v cc || command -v gcc || true)"
if [ ! -d "$QML/Bluetooth" ] || [ ! -d "$QML/DBus" ] || ! command -v dbus-run-session >/dev/null; then
    echo "SKIP: no Qore.Bluetooth or Qore.DBus plugin, or no dbus-run-session"; exit 0
fi
if ! python3 -c 'import dbus' 2>/dev/null; then
    echo "SKIP: no python3-dbus"; exit 0
fi
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
export BIN HELPERS tmp
fail=0

check() {   # check <name> <expected output> <command>
    timeout 30 bash -c "$3" >"$tmp/$1.out" 2>"$tmp/$1.err"; local rc=$?
    { [ $rc = 0 ] && [ "$(cat "$tmp/$1.out")" = "$2" ]; } \
        || { echo "FAIL: $1: exit code $rc, expected: $2"; head -8 "$tmp/$1.out" "$tmp/$1.err"; } >"$tmp/$1.fail"
}

cat >"$tmp/call.py" <<'PY'
# call.py <name> <path> <interface> <method> <signature> <arguments>: prints the answer
import sys, dbus
name, path, iface, method, sig, args = sys.argv[1:7]
try:
    r = dbus.SessionBus().call_blocking(name, path, iface, method, sig, eval(args), timeout=5)
    print("ok" if r is None else "keys " + str(len(r)))
except dbus.DBusException as e:
    print(e.get_dbus_name().split(".")[-1])
PY

cat >"$tmp/gatt.js" <<'JS'
var bt = require("qore:bluetooth"), D = require("qore:dbus");
var me = new D.DBusConnection("session").baseService();
var server = new bt.GattServer(), kept = [], C = "org.bluez.GattCharacteristic1", P = [];
server.bus = "session";
function characteristic(uuid) { var c = new bt.GattCharacteristic(); c.uuid = uuid; return c; }
for (var i = 0; i < 3; i++) {
    var s = new bt.GattService();
    s.uuid = "fff" + i;
    kept.push(characteristic("aaa" + i));
    s.addCharacteristic(kept[i]);
    s.addCharacteristic(characteristic("bbb" + i));
    server.addService(s);
    P.push(s);
}
server.services.push(new bt.GattService());      // refused here: no document knows the type
server.active = true;
// The tree is served from here on; BlueZ's answer comes later.
var paths = kept.map(function (c) { return c.path; }), root = server.path;
kept[0].destroy();
P[1].destroy();
P = null; kept = null;
function ask(path, iface, method, sig, args) {
    var p = new QProcess();
    p.start("python3", [Sys.getenv("tmp") + "/call.py", me, path, iface, method, sig, args]);
    return signalToPromise(p, "finished").then(function () {
        console.log(method, sig, p.readAllStandardOutput().toString().trim());
    });
}
var junk = [];
setTimeout(function () {
    gc();
    for (var i = 0; i < 2000; i++) junk.push(new QTimer());
    ask(paths[0], C, "ReadValue", "a{sv}", "[{}]")
        .then(function () { return ask(paths[1], C, "ReadValue", "a{sv}", "[{}]"); })
        .then(function () { return ask(paths[2], C, "ReadValue", "a{sv}", "[{}]"); })
        .then(function () { return ask(root, "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", "", "[]"); })
        .then(function () { return ask(paths[2], C, "ReadValue", "a{ii}", "[{1: 2}]"); })
        .then(function () { return ask(paths[2], C, "ReadValue", "(si)", "[('a', 1)]"); })
        .then(function () { return ask(paths[2], C, "ReadValue", "as", "[['a']]"); })
        .then(function () { return ask(paths[2], C, "WriteValue", "sa{sv}", "['text', {}]"); })
        .then(function () { server.active = false; exit(0); });
}, 100);
JS
# fake-bluez.py accepts the registration, so the tree stays served.
check gatt "$(printf '%s\n' 'ReadValue a{sv} UnknownObject' 'ReadValue a{sv} UnknownObject' \
    'ReadValue a{sv} keys 0' 'GetManagedObjects  keys 5' 'ReadValue a{ii} NotSupported' \
    'ReadValue (si) NotSupported' 'ReadValue as NotSupported' 'WriteValue sa{sv} NotSupported')" \
    'exec timeout 25 dbus-run-session -- bash -c '\''
        export DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS
        coproc F { exec python3 "$HELPERS/fake-bluez.py"; }; read -r _ <&"${F[0]}"
        "$BIN" "$tmp/gatt.js"; rc=$?; kill $F_PID; exit $rc'\' &

if [ -z "$CC" ]; then
    echo "note: no C compiler, J-Link and LePhy parts left out"
else
    if [ -d "$QML/JLink" ]; then
        "$CC" -shared -fPIC -o "$tmp/libjlink-stub.so" helpers/jlink-stub.c || fail=1
        cat >"$tmp/jlink.js" <<'JS'
var RttSession = require("qore:jlink").RttSession;
var s = new RttSession(), next = 10;
s.open({ transport: "jlink", device: "X" });
s.channel(1); s.channel(2);
s.channel(0).textReceived.connect(function () {
    for (var i = 0; i < 20; i++) s.channel(next++);
});
setTimeout(function () { console.log("channels up to", next); s.close(); exit(0); }, 200);
JS
        # Freed memory is filled, so a read from the old list names a channel far away.
        check jlink "channels up to 70" 'MALLOC_PERTURB_=165 QOREJS_JLINK_LIB="$tmp/libjlink-stub.so" STUB_HELLO=1 "$BIN" "$tmp/jlink.js"' &
    fi
    "$CC" -shared -fPIC -o "$tmp/hci-shim.so" helpers/hci-shim.c -ldl || fail=1
    cat >"$tmp/phy.js" <<'JS'
var LePhy = require("qore:bluetooth").LePhy, phy = new LePhy();
phy.updated.connect(function (address, tx, rx, status) {
    console.log("updated", tx, rx, status, phy.read("AA:BB:CC:DD:EE:02").tx);
    phy.adapter = "hci1";
    exit(0);
});
console.log("read", phy.read("AA:BB:CC:DD:EE:01").tx);
JS
    check phy "$(printf '%s\n' 'read 1M' 'updated 2M 2M 0 1M')" 'LD_PRELOAD="$tmp/hci-shim.so" HCI_MODE=event-first timeout 10 "$BIN" "$tmp/phy.js"' &
fi
wait
for f in "$tmp"/*.fail; do [ -e "$f" ] && { cat "$f"; fail=1; }; done
[ $fail = 0 ] && echo "test-bluetooth-crash: OK"
exit $fail
