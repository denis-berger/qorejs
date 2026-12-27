#!/usr/bin/env bash
# Qore.Bluetooth without a radio (plans/030-global-review.md, R7-4 to R7-25): the central
# against helpers/fake-ble-peer.py, the BlueZ elements against helpers/fake-bluez.py, LePhy
# against helpers/hci-shim.c. Each part has its own private bus.
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
HELPERS="$PWD/helpers"
CC="$(command -v cc || command -v gcc || true)"
if [ ! -d "$(dirname "$BIN")/qml/Qore/Bluetooth" ] || [ ! -d "$(dirname "$BIN")/qml/Qore/DBus" ] \
    || ! command -v dbus-run-session >/dev/null; then
    echo "SKIP: no Qore.Bluetooth or Qore.DBus plugin, or no dbus-run-session"; exit 0
fi
if ! python3 -c 'import dbus, gi' 2>/dev/null; then
    echo "SKIP: no python3-dbus or python3-gi"; exit 0
fi
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
export BIN HELPERS tmp BLUETOOTH_FORCE_DBUS_LE_VERSION=5.80 QT_LOGGING_RULES='qt.bluetooth*=false'
fail=0

judge() {   # judge <name> <exit code> <expected output>
    { [ "$2" = 0 ] && [ "$(cat "$tmp/$1.out")" = "$3" ]; } \
        || { echo "FAIL: $1: exit code $2"; diff <(echo "$3") "$tmp/$1.out"; head -8 "$tmp/$1.err"; } >"$tmp/$1.fail"
}

# with <helper> <name> <script> <expected output>: org.bluez is the helper; its own lines
# go to $tmp/<name>.bluez.
with() {
    HELPER="$1" NAME="$2" SCRIPT="$tmp/$3" timeout 40 dbus-run-session -- bash -c '
        export DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS PEER_LOG="$tmp/$NAME.bluez"
        python3 "$HELPERS/$HELPER" >"$PEER_LOG" 2>&1 & export PEER_PID=$!
        for i in $(seq 100); do grep -q READY "$PEER_LOG" && break; sleep 0.05; done
        timeout 20 "$BIN" "$SCRIPT"; rc=$?; kill $PEER_PID 2>/dev/null; exit $rc' \
        >"$tmp/$2.out" 2>"$tmp/$2.err"
    judge "$2" $? "$4"
}

# ---- the central ---------------------------------------------------------------------
cat >"$tmp/central.js" <<'JS'
var bt = require("qore:bluetooth"), D = require("qore:dbus");
function full(s) { return "{0000" + s + "-0000-1000-8000-00805f9b34fb}"; }
module.exports = {
    bt: bt, full: full,
    ctl: new D.QDBusInterface("org.bluez", "/ctl", "x.Ctl", "system"),
    hex: function (b) { return Array.from(new Uint8Array(b)).join(" "); },
    say: function (label, fn) {
        try { fn(); console.log(label); } catch (e) { console.log(label, e.name); }
    },
    after: function (ms) { return new Promise(function (r) { setTimeout(r, ms); }); },
    scan: function (fn) {
        var agent = new bt.QBluetoothDeviceDiscoveryAgent(), peer = null;
        agent.setLowEnergyDiscoveryTimeout(200);
        agent.deviceFound.connect(function (d) { if (d.name === "peer") peer = d; });
        agent.finished.connect(function () { fn(peer, agent); });
        agent.start(bt.QBluetoothDeviceDiscoveryAgent.LowEnergyMethod);
    },
    // fn(service, controller) with the details of fff0, for every link
    open: function (fn) {
        this.scan(function (peer) {
            var c = bt.Bluetooth.central(peer);
            c.connected.connect(function () { c.discoverServices(); });
            c.discoveryFinished.connect(function () {
                var s = c.createServiceObject(full("fff0"));
                s.stateChanged.connect(function (state) {
                    if (state === bt.QLowEnergyService.RemoteServiceDiscovered) fn(s, c);
                });
                s.discoverDetails();
            });
            c.connectToDevice();
        });
    }
};
JS
cat >"$tmp/handles.js" <<'JS'
var C = require("./central.js"), full = C.full;
C.open(function (s, c) {
    var all = s.characteristics(), b = s.characteristic(full("fff2"));
    var label = b.descriptor(full("2901")), cccd = b.cccd();
    // Qt's BlueZ backend reads and writes by UUID, so both handles act on the first one.
    console.log("reports", all[2] !== all[3], all[2].uuid === all[3].uuid);
    console.log("descriptor", label.uuid === full("2901"), label.valid, C.hex(label.value));
    console.log("cccd", cccd !== all[0].cccd(), cccd === b.cccd(), b.descriptors().indexOf(cccd));
    s.descriptorWritten.connect(function (d, v) {
        console.log("written", d === cccd, C.hex(v), C.hex(d.value));
        s.readCharacteristic(b);
    });
    s.characteristicRead.connect(function (h, v) {
        console.log("read", h === b, C.hex(v));
        var log = new QFile(Sys.getenv("PEER_LOG"));
        log.open(QIODevice.ReadOnly);
        console.log(log.readAll().toString().split("\n")[1]);
        try { all[0].destroy(); } catch (e) { console.log("kept"); }
        c.disconnectFromDevice();
        exit(0);
    });
    s.writeDescriptor(cccd, "\x01\x00");
});
JS
cat >"$tmp/bytes.js" <<'JS'
var C = require("./central.js");
C.open(function (s, c) {
    var h = s.characteristic(C.full("fff1")), u = new Uint8Array([6, 7, 8, 9]);
    s.characteristicWritten.connect(function (h, v) { console.log("wrote", C.hex(v)); });
    var values = [u.subarray(1, 3), new DataView(u.buffer, 2), u.buffer, [1, 255], "h\u00e9", new ArrayBuffer(0),
                  5, null, undefined, { a: 1 }, [300], [-1], ["x"]];
    var chain = Promise.resolve();
    values.forEach(function (v) {
        chain = chain.then(function () {
            C.say("write", function () { s.writeCharacteristic(h, v); });
            return C.after(40);
        });
    });
    chain.then(function () {
        C.say("descriptor", function () { s.writeDescriptor(h.cccd(), 1); });
        c.disconnectFromDevice();
        exit(0);
    });
});
JS
cat >"$tmp/reconnect.js" <<'JS'
var C = require("./central.js"), links = 0, first = null;
C.open(function (s, c) {
    links++;
    console.log("link", links, "new service", s !== first, "same within the link",
                s === c.createServiceObject(C.full("fff0")), "characteristics", s.characteristics().length);
    if (first) console.log("the old one", first.state, first.uuid === s.uuid);
    first = s;
    if (links === 3) { c.disconnectFromDevice(); return; }       // and the script ends
    var again = function () {
        c.disconnected.disconnect(again);
        gc();
        setTimeout(function () { gc(); c.connectToDevice(); }, 50);
    };
    c.disconnected.connect(again);
    c.disconnectFromDevice();
});
JS
cat >"$tmp/scan.js" <<'JS'
var C = require("./central.js"), Agent = C.bt.QBluetoothDeviceDiscoveryAgent;
function kib() {
    var f = new QFile("/proc/self/statm");
    f.open(QIODevice.ReadOnly);
    return +f.readAll().toString().split(" ")[1] * 4;
}
C.say("agent of no adapter", function () { new Agent("garbage").start(2); });
C.scan(function (peer, agent) {
    C.say("central of no adapter", function () { C.bt.Bluetooth.central(peer, "garbage"); });
    C.say("central of an adapter", function () { C.bt.Bluetooth.central(peer, "00:11:22:33:44:55"); });
    agent = new Agent();
    agent.setLowEnergyDiscoveryTimeout(0);
    var found = 0, round = 0, before = 0, kept = null;
    agent.deviceFound.connect(function (d) { found++; if (!kept && d.name !== "peer") kept = d; });
    function next() {
        agent.stop();
        agent.start(2);
        C.ctl.call("Adverts", [4000]);
        C.after(300).then(function () {
            gc(); gc();
            if (++round === 3) before = kib();
            if (round < 9) return next();
            var grown = kib() - before;         // 75 MB with handles that stay
            console.log("found", found >= 36000, "kept", kept.name, "grown", grown < 20000 ? "little" : grown);
            agent.stop();
            new Agent().start(0);          // nothing to look for: the script ends
        });
    }
    next();
});
JS
cat >"$tmp/singleton.qml" <<'QML'
import QtQml
import Qore.Bluetooth
Timer {
    running: true; interval: 0
    onTriggered: {
        try { console.log(Bluetooth.central(null)) } catch (e) { console.log(e.name) }
        Qt.exit(0)
    }
}
QML

# ---- the BlueZ elements --------------------------------------------------------------
cat >"$tmp/ask.py" <<'PY'
# ask.py <name> <path> <interface> <method> <signature> <arguments>: prints the answer
import sys, dbus
name, path, iface, method, sig, args = sys.argv[1:7]
try:
    r = dbus.SessionBus().call_blocking(name, path, iface, method, sig, eval(args), timeout=5)
    print("ok" if r is None else "ok " + (" ".join(map(str, map(int, r))) if isinstance(r, dbus.Array) else str(r)))
except dbus.DBusException as e:
    print(e.get_dbus_name().split(".")[-1])
PY
cat >"$tmp/notice.py" <<'PY'
# notice.py <name> <path> <interface> <method> <signature> <arguments> <mark>: a call that wants
# no answer, then one that does, then the signal t.Mark.<mark>: both are done
import sys, dbus, dbus.lowlevel
name, path, iface, method, sig, args, mark = sys.argv[1:8]
bus = dbus.SessionBus()
call = dbus.lowlevel.MethodCallMessage(name, path, iface, method)
call.append(*eval(args), signature=sig)
call.set_no_reply(True)
bus.send_message(call)
bus.call_blocking(name, path, "org.freedesktop.DBus.Introspectable", "Introspect", "", [], timeout=5)
bus.send_message(dbus.lowlevel.SignalMessage("/", "t.Mark", mark))
bus.flush()
PY
cat >"$tmp/bluez.js" <<'JS'
var bt = require("qore:bluetooth"), D = require("qore:dbus");
var me = new D.DBusConnection("system").baseService();
var hold = setInterval(function () {}, 1000);
module.exports = {
    bt: bt,
    ask: function (path, iface, method, sig, args) {
        var p = new QProcess();
        p.start("python3", [Sys.getenv("tmp") + "/ask.py", me, path, iface, method, sig, args]);
        return signalToPromise(p, "finished").then(function () { return p.readAllStandardOutput().toString().trim(); });
    },
    fake: function (method) {
        return new D.QDBusInterface("org.bluez", "/org/bluez", "io.qorejs.FakeBluez", "system").call(method)[0];
    },
    log: function () {
        var f = new QFile(Sys.getenv("PEER_LOG"));
        f.open(QIODevice.ReadOnly);
        return f.readAll().toString();
    },
    after: function (ms) { return new Promise(function (r) { setTimeout(r, ms); }); },
    until: function (what, fn) {
        var tries = 0;
        return new Promise(function (resolve) {
            (function look() {
                if (fn()) return resolve();
                if (++tries > 100) { console.log("never:", what); exit(1); return; }
                setTimeout(look, 50);
            })();
        });
    },
    server: function () {
        var s = new bt.GattServer(), v = new bt.GattService(), c = new bt.GattCharacteristic();
        v.uuid = "fff0"; c.uuid = "fff1";
        c.flags = ["read", "write", "notify", "authorize"];
        c.value = [9];
        v.addCharacteristic(c);
        s.addService(v);
        s.errorOccurred.connect(function (m) { console.log("error", m); });
        return { server: s, service: v, c: c };
    },
    CHAR: "org.bluez.GattCharacteristic1",
    end: function (promise) {
        promise.then(function () { exit(0); }).catch(function (e) { console.log("threw", e); exit(1); });
    }
};
JS
cat >"$tmp/gatt.js" <<'JS'
var B = require("./bluez.js"), t = B.server(), c = t.c, mode = "";
B.fake("Connect");                               // before the server is there
var changes = 0;
t.server.connectionChanged.connect(function () { changes++; });
c.writeRequested.connect(function (r) {
    if (r.prepareAuthorize) console.log("only asks");
    if (mode === "throw") throw new Error("a handler that fails");
    if (mode === "defer") { r.defer(); setTimeout(function () { r.resolve(); }, 20); throw new Error("after defer"); }
    if (mode) r.reject(mode);
});
c.readRequested.connect(function (r) { if (mode === "throw") throw new Error("a handler that fails"); });
function write(as, bytes, options) {
    return function () {
        mode = as;
        return B.ask(c.path, B.CHAR, "WriteValue", "aya{sv}", "[dbus.ByteArray(" + bytes + "), " + (options || "{}") + "]")
            .then(function (r) { console.log("write", as, r, "value", Array.from(new Uint8Array(c.value)).join(" ")); });
    };
}
t.server.active = true;
B.end(B.until("registered", function () { return t.server.registered && t.server.connections.length; })
    .then(function () { console.log("connected before", t.server.connections.join(), "changes", changes); })
    .then(write("", "b'\\x01'", "{'prepare-authorize': True}"))
    .then(write("", "b'\\x02'"))
    .then(write("throw", "b'\\x03'"))
    .then(write("defer", "b'\\x04'"))
    .then(write("NotPermitted", "b'\\x05'"))
    .then(write("not permitted", "b'\\x05'"))
    .then(write("org.bluez.Error.", "b'\\x05'"))
    .then(function () { mode = "throw"; return B.ask(c.path, B.CHAR, "ReadValue", "a{sv}", "[{}]"); })
    .then(function (r) { console.log("read throw", r); })
    .then(function () { return B.ask(c.path, "org.freedesktop.DBus.Introspectable", "Introspect", "", "[]"); })
    .then(function (r) {
        console.log("introspection", /property name="Notifying" type="b"/.test(r), /property name="Flags" type="as"/.test(r),
                    /property name="Service" type="o"/.test(r), /DBus.Properties/.test(r));
    }));
JS
cat >"$tmp/pairing.js" <<'JS'
var B = require("./bluez.js"), agent = new B.bt.PairingAgent(), answer;
var DEV = "dbus.ObjectPath('/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF')", chain;
agent.confirmationRequested.connect(function (r) { r.resolve.apply(r, answer); });
agent.passkeyRequested.connect(function (r) { r.resolve.apply(r, answer); });
agent.active = true;
chain = B.until("registered", function () { return agent.registered; });
function ask(method, sig, args, values) {
    values.forEach(function (v) {
        chain = chain.then(function () {
            answer = v;
            return B.ask(agent.path, "org.bluez.Agent1", method, sig, args);
        }).then(function (r) { console.log(method, JSON.stringify(v), r); });
    });
}
ask("RequestConfirmation", "ou", "[" + DEV + ", 5]", [[], [true], [false], [null], [0], [1], [""], ["no"], [{}]]);
ask("RequestPasskey", "o", "[" + DEV + "]", [[7], [0], [], [true], [false], ["12"], [1.5], [1000000]]);
B.end(chain);
JS
cat >"$tmp/restart.js" <<'JS'
var B = require("./bluez.js"), t = B.server(), events = [], fake = null;
t.server.connectionChanged.connect(function (address, on) { events.push("connection " + on); });
t.c.notifyingChanged.connect(function () { events.push("notifying " + t.c.notifying); });
function told(label) { console.log(label + ":", events.join(", "), "|", t.server.connections.length, t.c.notifying); events = []; }
function central() {
    B.fake("Connect");
    return B.ask(t.c.path, B.CHAR, "StartNotify", "", "[]").then(function () {
        return B.until("connection and subscription", function () { return events.length === 2; });
    });
}
t.server.active = true;
B.end(B.until("registered", function () { return t.server.registered; })
    .then(central)
    .then(function () {
        told("connected");
        var kill = new QProcess();
        kill.start("kill", ["-KILL", Sys.getenv("PEER_PID")]);
        return B.until("gone", function () { return !t.server.registered; });
    })
    .then(function () {
        told("daemon gone");
        fake = new QProcess();
        fake.start("python3", [Sys.getenv("HELPERS") + "/fake-bluez.py"]);
        return B.until("registered again", function () { return t.server.registered; });
    })
    .then(central)
    .then(function () { told("connected again"); fake.kill(); }));
JS
cat >"$tmp/move.js" <<'JS'
var B = require("./bluez.js"), bt = B.bt;
function on(o, label) {
    o.errorOccurred.connect(function (m) { console.log(label, "error:", m.split(/: org\./)[0]); });
    o.active = true;
    return o;
}
function beacon(data, label) {
    var a = new bt.LEAdvertisement();
    a.manufacturerData = data;
    return on(a, label);
}
function count(re) { return (B.log().match(re) || []).length; }
var adv = beacon({ 1: [1] }, "beacon"), agent, t, w;
B.end(B.until("registered", function () { return adv.registered; })
    .then(function () { adv.adapter = "hci7"; return B.until("given up", function () { return !adv.active; }); })
    .then(function () {
        console.log("left on hci0:", B.fake("Registered").length);
        agent = new bt.PairingAgent();
        agent.capability = "NoInputNoOutput";
        on(agent, "agent");
        return B.until("registered", function () { return agent.registered; });
    })
    .then(function () {
        agent.capability = "KeyboardDisplay";
        agent.defaultAgent = !agent.defaultAgent;
        return B.until("registered anew", function () { return count(/^RegisterAgent/gm) === 2 && agent.registered; });
    })
    .then(function () {
        console.log("agent registered", count(/^RegisterAgent/gm), "times, taken back", count(/^UnregisterAgent/gm));
        agent.active = false;
        var typo = new bt.LEAdvertisement();
        typo.bus = "sesion";
        on(typo, "bus");
        t = B.server();
        w = new bt.GattService();
        w.uuid = "fff1";
        w.addCharacteristic(t.c);
        t.server.addService(w);
        t.server.active = true;
        var key = beacon({ "010": [1], "0x0B": [2] }, "keys");
        return B.until("registered", function () { return key.registered; }).then(function () {
            return B.ask(key.path, "org.freedesktop.DBus.Properties", "Get", "ss", "['org.bluez.LEAdvertisement1', 'ManufacturerData']");
        });
    })
    .then(function (r) { console.log("companies", (r.match(/UInt16\(\d+\)/g) || []).join(" ")); }));
JS
cat >"$tmp/notices.js" <<'JS'
// BlueZ sends its notices without wanting an answer. The bus would drop one and log it as
// rejected, so none may be sent. dbus-monitor shows what the elements send.
var B = require("./bluez.js"), D = require("qore:dbus"), t = B.server(), seen = [], marks = 0, log = "";
var me = new D.DBusConnection("system").baseService(), DEV = "'/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF'";
var agent = new B.bt.PairingAgent(), adv = new B.bt.LEAdvertisement(), monitor = new QProcess();
var AGENT = "org.bluez.Agent1", ADV = "org.bluez.LEAdvertisement1", PROPS = "org.freedesktop.DBus.Properties";
agent.passkeyDisplayed.connect(function (a, key) { seen.push("passkey " + key); });
agent.pinCodeDisplayed.connect(function (a, pin) { seen.push("pin " + pin); });
agent.canceled.connect(function () { seen.push("canceled"); });
agent.authorizationRequested.connect(function (r) { seen.push("asked"); r.resolve(true); });
agent.registeredChanged.connect(function () { seen.push("registered " + agent.registered); });
t.c.notifyingChanged.connect(function () { seen.push("notifying " + t.c.notifying); });
adv.advertisementChanged.connect(function () { seen.push("power " + adv.txPower); });
adv.registeredChanged.connect(function () { seen.push("registered " + adv.registered); });
monitor.readyRead.connect(function () { log += monitor.readAllStandardOutput().toString(); });
function run(argv) {
    var p = new QProcess();
    p.start(argv[0], argv.slice(1));
    return signalToPromise(p, "finished");
}
function notice(label, path, iface, method, sig, args) {
    return function () {
        var mark = "Done" + ++marks, from = log.length;
        seen = [];
        return run(["python3", Sys.getenv("tmp") + "/notice.py", me, path, iface, method, sig, args, mark])
            .then(function () { return B.until(label, function () { return log.indexOf("member=" + mark + "\n") > 0; }); })
            .then(function () {
                // the one answer is that of Introspect
                console.log(label + ":", log.slice(from).match(/^(method return|error) /gm).length - 1, seen.join() || "-");
            });
    };
}
agent.active = adv.active = t.server.active = true;
monitor.start("dbus-monitor", ["--session", "type='method_return',sender='" + me + "'", "type='error',sender='" + me + "'",
                               "interface='t.Mark'"]);
B.end(B.until("registered", function () { return agent.registered && adv.registered && t.server.registered; })
    .then(function () {
        return B.until("monitor", function () {
            run(["dbus-send", "--session", "/", "t.Mark.Ready"]);
            return log.indexOf("member=Ready\n") > 0;
        });
    })
    .then(notice("DisplayPasskey", agent.path, AGENT, "DisplayPasskey", "ouq", "[" + DEV + ", 7, 0]"))
    .then(notice("DisplayPinCode", agent.path, AGENT, "DisplayPinCode", "os", "[" + DEV + ", '0007']"))
    .then(notice("RequestAuthorization", agent.path, AGENT, "RequestAuthorization", "o", "[" + DEV + "]"))
    .then(notice("Cancel", agent.path, AGENT, "Cancel", "", "[]"))
    .then(notice("agent, no method", agent.path, AGENT, "Nothing", "", "[]"))
    .then(notice("agent, no interface", agent.path, "x.Y", "Nothing", "", "[]"))
    .then(notice("agent Release", agent.path, AGENT, "Release", "", "[]"))
    .then(notice("StartNotify", t.c.path, B.CHAR, "StartNotify", "", "[]"))
    .then(notice("StopNotify", t.c.path, B.CHAR, "StopNotify", "", "[]"))
    .then(notice("characteristic, no method", t.c.path, B.CHAR, "Nothing", "", "[]"))
    .then(notice("GetAll", t.c.path, PROPS, "GetAll", "s", "['" + B.CHAR + "']"))
    .then(notice("GetManagedObjects", t.server.path, "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", "", "[]"))
    .then(notice("server, no object", t.server.path + "/none", PROPS, "GetAll", "s", "['x']"))
    .then(notice("Set", adv.path, PROPS, "Set", "ssv", "['" + ADV + "', 'TxPower', dbus.Int16(3)]"))
    .then(notice("Get", adv.path, PROPS, "Get", "ss", "['" + ADV + "', 'TxPower']"))
    .then(notice("Get, no property", adv.path, PROPS, "Get", "ss", "['" + ADV + "', 'Nothing']"))
    .then(notice("beacon Release", adv.path, ADV, "Release", "", "[]"))
    .then(function () { monitor.kill(); }));
JS

# ---- LePhy ---------------------------------------------------------------------------
cat >"$tmp/phy.js" <<'JS'
var phy = new (require("qore:bluetooth").LePhy)();
function address(n) { return "AA:BB:CC:DD:EE:0" + n; }
phy.errorOccurred.connect(function (m) { console.log("error", m); });
phy.updated.connect(function (a, tx, rx, status) { console.log("updated", a, tx, status); });
if (argv[1] === "refused") {
    [9, 5, 8, 1, 2, 3, 4, 6, 7].forEach(function (n) { phy.request(address(n), "2m"); });
} else if (argv[1] === "peer") {
    console.log(phy.read(address(4)).tx);                // link 1 changes meanwhile
    console.log("coding", phy.request(address(4), "coded", "s4"));
} else {
    phy.request(address(1), "2m");                       // the adapter goes
    setTimeout(function () { console.log("again", phy.read(address(2)).tx); }, 100);
}
setTimeout(function () { exit(0); }, 200);
JS
phy() {     # phy <name> <HCI_MODE> <expected output>
    LD_PRELOAD="$tmp/hci-shim.so" HCI_MODE="$2" timeout 10 "$BIN" "$tmp/phy.js" "$1" >"$tmp/$1.out" 2>"$tmp/$1.err"
    judge "$1" $? "$3"
}

with fake-ble-peer.py handles handles.js 'reports true true
descriptor true true 66
cccd true true 1
written true 1 0 1 0
read true 2
notify fff2
kept' &
with fake-ble-peer.py bytes bytes.js 'write
wrote 7 8
write
wrote 8 9
write
wrote 6 7 8 9
write
wrote 1 255
write
wrote 104 195 169
write
wrote 
write TypeError
write TypeError
write TypeError
write TypeError
write TypeError
write TypeError
write TypeError
descriptor TypeError' &
with fake-ble-peer.py reconnect reconnect.js 'link 1 new service true same within the link true characteristics 4
link 2 new service true same within the link true characteristics 4
the old one 0 true
link 3 new service true same within the link true characteristics 4
the old one 0 true' &
with fake-ble-peer.py scan scan.js 'agent of no adapter TypeError
central of no adapter TypeError
central of an adapter
found true kept x1 grown little' &
with fake-ble-peer.py singleton singleton.qml 'TypeError' &
with fake-bluez.py gatt gatt.js 'connected before AA:BB:CC:DD:EE:FF changes 0
only asks
write  ok value 9
write  ok value 2
write throw Failed value 2
write defer ok value 4
write NotPermitted NotPermitted value 4
write not permitted Failed value 4
write org.bluez.Error. Failed value 4
read throw Failed
introspection true true true true' &
with fake-bluez.py pairing pairing.js 'RequestConfirmation [] Rejected
RequestConfirmation [true] ok
RequestConfirmation [false] Rejected
RequestConfirmation [null] Rejected
RequestConfirmation [0] Rejected
RequestConfirmation [1] Rejected
RequestConfirmation [""] Rejected
RequestConfirmation ["no"] Rejected
RequestConfirmation [{}] Rejected
RequestPasskey [7] ok 7
RequestPasskey [0] ok 0
RequestPasskey [] Rejected
RequestPasskey [true] Rejected
RequestPasskey [false] Rejected
RequestPasskey ["12"] Rejected
RequestPasskey [1.5] Rejected
RequestPasskey [1000000] Rejected' &
with fake-bluez.py notices notices.js 'DisplayPasskey: 0 passkey 7
DisplayPinCode: 0 pin 0007
RequestAuthorization: 0 asked
Cancel: 0 canceled
agent, no method: 0 -
agent, no interface: 0 -
agent Release: 0 registered false
StartNotify: 0 notifying true
StopNotify: 0 notifying false
characteristic, no method: 0 -
GetAll: 0 -
GetManagedObjects: 0 -
server, no object: 0 -
Set: 0 power 3
Get: 0 -
Get, no property: 0 -
beacon Release: 0 registered false' &
with fake-bluez.py restart restart.js 'connected: connection true, notifying true | 1 true
daemon gone: notifying false, connection false | 0 false
connected again: connection true, notifying true | 1 true' &
with fake-bluez.py move move.js 'beacon error: RegisterAdvertisement
left on hci0: 0
agent registered 2 times, taken back 1
bus error: bus must be "system" or "session", got "sesion"
error GattCharacteristic fff1: in two services
companies UInt16(10) UInt16(11)' &
if [ -n "$CC" ] && "$CC" -shared -fPIC -o "$tmp/hci-shim.so" helpers/hci-shim.c -ldl; then
    phy refused refuse-2,silent 'error LePhy: LE Set PHY to AA:BB:CC:DD:EE:05 refused (status 0x0c)' &
    phy peer event-first "1M
error LePhy: unknown coding 's4' (s2, s8)
coding false
updated AA:BB:CC:DD:EE:01 2M 0" &
    phy gone gone 'error LePhy: adapter hci0 is gone
again 1M' &
else
    echo "note: no C compiler, LePhy parts left out"
fi
wait
for f in "$tmp"/*.fail; do [ -e "$f" ] && { cat "$f"; fail=1; }; done
[ $fail = 0 ] && echo "test-bluetooth-binding: OK"
exit $fail
