#!/usr/bin/env bash
# requires: dbus
# The D-Bus binding on a private bus, against a python peer
# (plans/030-global-review.md, R6-3 to R6-10 and R6-17 to R6-23):
#   answers   what a served object answers: errors by name, types, limits
#   calls     errors without a text, void replies, a callback that throws
#   lifetime  calls and subscriptions outlive the garbage collector, but a
#             subscription keeps no process; unregister() gives the memory back
#   buses     names of buses, and a `bus` that changes after an export
#   tree      Introspect and GetManagedObjects across two DBusConnections
#   variants  values with a type of their own, sent and answered
#             (plans/done/031-dbus-typed-values.md)
#   timeout   setTimeout(), and the flag that lets polkit ask
#   sender    message() of a served object, and that of a signal
#   emits     signals of its own that a served object declares and sends
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
ROOT="$(dirname "$BIN")"
if [ ! -d "$ROOT/qml/Qore/DBus" ] || ! command -v dbus-run-session >/dev/null \
   || ! python3 -c 'import dbus, gi' 2>/dev/null; then
    echo "SKIP: no Qore.DBus plugin, dbus-run-session or python3-dbus"; exit 0
fi
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
export BIN ROOT tmp
fail=0

check() {   # check <name> <expected output> <command>
    (
        printf '%s\n' "$2" >"$tmp/$1.want"
        cd "$tmp" || exit
        timeout 20 dbus-run-session -- bash -c "$3" >"$1.out" 2>"$1.err"; rc=$?
        [ $rc = 0 ] && cmp -s "$1.want" "$1.out" ||
            { echo "FAIL: $1 (exit code $rc)"; diff "$1.want" "$1.out"; head -8 "$1.err"; } >"$1.fail"
    ) &
}

# call.py: one line per call read from stdin, "member | arguments | signature".
cat >"$tmp/call.py" <<'PY'
import sys, dbus
bus = dbus.SessionBus()
for _ in range(100):
    if bus.name_has_owner("a.b"):
        break
    __import__("time").sleep(0.05)
for line in sys.stdin:
    if not line.strip():
        continue
    member, args, sig = [x.strip() for x in line.split("|")]
    iface, _, name = member.rpartition(".")
    try:
        r = bus.call_blocking("a.b", "/x", iface or "a.b", name, sig, eval("[" + args + "]"), timeout=3)
        print(name, "ok", "" if r is None else str(r) if isinstance(r, str) else
              [str(x) for x in r] if isinstance(r, (list, dict)) else int(r))
    except dbus.DBusException as e:
        print(name, e.get_dbus_name().replace("org.freedesktop.DBus.Error", "DBus"), "-", e.get_dbus_message())
PY

cat >"$tmp/served.js" <<'JS'
var D = require("qore:dbus"), c = new D.DBusConnection();
var stored = 1;
c.exportObject("/x", { interface: "a.b",
    properties: {
        P: { type: "s", get() { throw "getter text"; } },
        N: { type: "q", get() { return stored; }, set(v) {
            if (v === 7) throw { __dbusError: "a.b.Refused", message: "not seven" };
            if (v === 8) throw "not eight";
            stored = v;
        } }
    },
    methods: {
        ThrowText:  { call() { throw "refused"; } },
        ThrowNamed: { call() { throw { __dbusError: "a.b.Named", message: "by name" }; } },
        ThrowInOut: { out: "s", call() { throw "no result"; } },
        AsyncText:  { async: true, call(r) { throw "refused later"; } },
        NoText:     { call() { return { __dbusError: "a.b.Silent" }; } },
        BadName:    { call() { return { __dbusError: "Failed", message: "m" }; } },
        BadReject:  { async: true, call(r) { r.reject("Failed", "m"); } },
        Error:      { out: "s", call() { return "" + new Error("a value"); } },
        BadPath:    { out: "o", call() { return "/\u00fc"; } },
        Nul:        { out: "s", call() { return "a\u0000b"; } },
        Big:        { out: "x", call() { return 9223372036854775808; } },
        BigT:       { out: "t", call() { return 18446744073709551616; } },
        MinX:       { out: "x", call() { return -9223372036854775808; } },
        Key:        { out: "a{qs}", call() { return { "12abc": "x" }; } },
        HexKey:     { out: "a{qs}", call() { return { "0xffff": "x" }; } },
        BoolKey:    { out: "a{bs}", call() { return { "yes": "x" }; } },
        Sig:        { out: "g", call() { return "a{sv}"; } },
        Takes:      { in: "o", call(v) { console.log("ran with", typeof v); } },
        List:       { in: "a{sas}", out: "as", call(v) { return Array.isArray(v.k) ? v.k : ["no array"]; } },
        Quit:       { call() { setTimeout(function () { exit(0); }, 50); } }
    } });
c.registerService("a.b");
JS
cat >"$tmp/asked" <<'TXT'
ThrowText  | |
ThrowNamed | |
ThrowInOut | |
AsyncText  | |
NoText     | |
BadName    | |
BadReject  | |
Error      | |
BadPath    | |
Nul        | |
Big        | |
BigT       | |
MinX       | |
Key        | |
HexKey     | |
BoolKey    | |
Sig        | |
Takes      | 5 | i
Takes      | "a", "b" | ss
List       | {"k": ["1", "2"]} | a{sas}
org.freedesktop.DBus.Properties.Get | "a.b", "P" | ss
org.freedesktop.DBus.Properties.Get | "a.b" | s
org.freedesktop.DBus.Properties.Set | "a.b", "N", "text" | ssv
org.freedesktop.DBus.Properties.Set | "a.b", "N", dbus.Int32(70000) | ssv
org.freedesktop.DBus.Properties.Set | "a.b", "N", dbus.Int32(7) | ssv
org.freedesktop.DBus.Properties.Set | "a.b", "N", dbus.UInt16(8) | ssv
org.freedesktop.DBus.Properties.Set | "a.b", "N", dbus.UInt16(9) | ssv
org.freedesktop.DBus.Properties.Get | "a.b", "N" | ss
Quit       | |
TXT
check answers "ThrowText io.qorejs.Error.JsError - refused
ThrowNamed a.b.Named - by name
ThrowInOut io.qorejs.Error.JsError - no result
AsyncText io.qorejs.Error.JsError - refused later
NoText a.b.Silent - a.b.Silent
BadName io.qorejs.Error.JsError - Failed: m
BadReject io.qorejs.Error.JsError - Failed: m
Error ok Error: a value
BadPath DBus.InvalidArgs - Method BadPath return value: '/ü' is not a valid D-Bus object path
Nul DBus.InvalidArgs - Method Nul return value: a D-Bus text cannot contain a NUL character
Big DBus.InvalidArgs
BigT DBus.InvalidArgs
MinX ok -9223372036854775808
Key DBus.InvalidArgs
HexKey ok ['65535']
BoolKey DBus.InvalidArgs
Sig ok a{sv}
Takes DBus.InvalidArgs - Method Takes takes 'o', got 'i'
Takes DBus.InvalidArgs - Method Takes takes 'o', got 'ss'
List ok ['1', '2']
Get DBus.Failed - property P getter threw: getter text
Get DBus.InvalidArgs - Get takes 'ss', got 's'
Set DBus.InvalidArgs - Property N is of type 'q'
Set DBus.InvalidArgs - Property N is of type 'q'
Set a.b.Refused - not seven
Set io.qorejs.Error.JsError - not eight
Set ok 
Get ok 9
Quit ok " '"$BIN" served.js & sed "s/ *| */|/g" asked | python3 call.py |
    sed -E "s/^((Big|BigT|Key|BoolKey) DBus.InvalidArgs) .*/\1/"; wait'

# kinds.py: what a value was on the wire. A variant is "<type>", one in another "<<type>>".
cat >"$tmp/kinds.py" <<'PY'
import dbus
CODES = [(dbus.Byte, "y"), (dbus.Boolean, "b"), (dbus.Int16, "n"), (dbus.UInt16, "q"), (dbus.Int32, "i"),
         (dbus.UInt32, "u"), (dbus.Int64, "x"), (dbus.UInt64, "t"), (dbus.Double, "d"),
         (dbus.ObjectPath, "o"), (dbus.Signature, "g"), (dbus.String, "s")]
def kind(v):
    if isinstance(v, dbus.Dictionary):
        t = "a{" + str(v.signature) + "}" + ("[" + " ".join(sorted("%s=%s" % (k, kind(x)) for k, x in v.items())) + "]" if v.signature[1:] == "v" else "")
    elif isinstance(v, dbus.Array):
        t = "a" + str(v.signature) + ("[" + " ".join(map(kind, v)) + "]" if v.signature == "v" else "")
    elif isinstance(v, dbus.Struct):
        t = "(" + "".join(map(kind, v)) + ")"
    else:
        t = next(c for k, c in CODES if isinstance(v, k))
    n = v.variant_level
    return "<" * n + t + ">" * n
PY

# --- calls and lifetime: a python peer
cat >"$tmp/peer.py" <<'PY'
import os, dbus, dbus.lowlevel as low, dbus.service
from kinds import kind
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib
DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
class Peer(dbus.service.Object):
    @dbus.service.method("p.q", async_callbacks=("ok", "err"))
    def Slow(self, ok, err): GLib.timeout_add(400, lambda: (ok(), False)[1])
    @dbus.service.method("p.q")
    def Void(self): pass
    @dbus.service.method("p.q", out_signature="s")
    def Kinds(self, *a): return " ".join(map(kind, a))
    @dbus.service.method("p.q")
    def Emit(self): self.Sig()
    @dbus.service.signal("p.q")
    def Sig(self): pass
def silent(connection, message):    # dbus-python cannot send an error without a text
    if isinstance(message, low.MethodCallMessage) and message.get_member() == "Silent":
        connection.send_message(low.ErrorMessage(message, "p.q.Silent", ""))
        return low.HANDLER_RESULT_HANDLED
    return low.HANDLER_RESULT_NOT_YET_HANDLED
peer = Peer(bus, "/p")
bus.add_message_filter(silent)
name = dbus.service.BusName("p.q", bus)
print("READY", flush=True)
GLib.MainLoop().run()
PY
cat >"$tmp/with-peer" <<'SH2'
coproc PEER { exec python3 peer.py; }
read -r _ <&"${PEER[0]}"
timeout 15 "$BIN" "$1"; rc=$?
kill "$PEER_PID"; exit $rc
SH2

cat >"$tmp/calls.js" <<'JS'
var D = require("qore:dbus"), p = new D.QDBusInterface("p.q", "/p", "p.q");
console.log("void", JSON.stringify(p.call("Void")), "[" + p.lastErrorName() + "]");
console.log("silent", String(p.call("Silent")), p.lastError(), p.lastErrorName());
function next(what, then) {
    p.callAsync(what, [], function (r, text, name) {
        console.log("async", what, JSON.stringify(r), "[" + text + "]", "[" + name + "]");
        then();
        throw new Error("thrown in " + what);
    });
}
next("Void", function () { next("Silent", function () {
    var none = new D.QDBusInterface("not a name", "/p", "p.q");
    none.callAsync("X", [], function (r, text, name) { console.log("invalid", text, name); });
}); });
JS
check calls "void [] []
silent undefined p.q.Silent p.q.Silent
async Void [] [] []
async Silent [] [p.q.Silent] [p.q.Silent]
invalid 'not a name' is not a valid D-Bus service name org.freedesktop.DBus.Error.InvalidArgs
2 uncaught" 'bash with-peer calls.js 2>calls.log; rc=$?
echo "$(grep -c "Uncaught exception in the callback of a D-Bus call: Error: thrown in" calls.log) uncaught"; exit $rc'

cat >"$tmp/lifetime.js" <<'JS'
var D = require("qore:dbus"), heard = { iface: 0, conn: 0, ended: 0, thrown: 0 };
function call(member) { new D.QDBusInterface("p.q", "/p", "p.q").call(member); }
function after(ms, fn) { setTimeout(fn, ms); }
(function () {
    new D.QDBusInterface("p.q", "/p", "p.q").callAsync("Slow", [], function (r, err) { console.log("slow answered", "[" + err + "]"); });
    new D.QDBusInterface("p.q", "/p", "p.q").subscribe("Sig", function () { heard.iface++; });
    new D.DBusConnection().subscribe("", "", "p.q", "Sig", function () { heard.conn++; });
    new D.DBusConnection().subscribe("", "", "p.q", "Sig", function () { heard.thrown++; throw "text"; });
    var i = new D.QDBusInterface("p.q", "/p", "p.q");
    i.subscribe("Sig", function () { heard.ended++; });
    console.log("unsubscribe", i.unsubscribe("Sig"), i.unsubscribe("Sig"), i.unsubscribe("Other"));
    var s = new D.DBusConnection().subscribe("", "", "p.q", "Sig", function () { heard.ended++; });
    s.unsubscribe(); s.unsubscribe();
})();
after(20, function () { gc(); gc(); });
after(100, function () { call("Emit"); });
after(500, function () {
    console.log(JSON.stringify(heard));
    // Exports and subscriptions, taken back: once the heap has its size (some 15000
    // of them), 10000 more take no memory.
    var c = new D.DBusConnection();
    function kib() { var f = new QFile("/proc/self/statm"); f.open(QIODevice.ReadOnly);
                     var s = f.readAll().toString(); f.close(); return +s.split(" ")[1] * 4; }
    var left = 10, start = 0;
    (function round() {
        for (var k = 0; k < 2500; k++) {
            c.exportObject("/g", { interface: "a.b", methods: { M: { call() {} } } }).unregister();
            c.subscribe("", "/g", "a.b", "S", round).unsubscribe();
        }
        gc();
        if (left === 4) start = kib();
        if (left--) { after(1, round); return; }
        var grown = kib() - start;
        console.log("memory", grown < 2000 ? "bounded" : "grew by " + grown + " KiB");
    })();
});     // and then the script ends, subscribed
JS
check lifetime 'unsubscribe true false false
slow answered []
{"iface":1,"conn":1,"ended":0,"thrown":1}
memory bounded
1 uncaught' 'bash with-peer lifetime.js 2>lifetime.log; rc=$?
echo "$(grep -c "Uncaught exception in the handler of D-Bus signal Sig: text" lifetime.log) uncaught"; exit $rc'

# --- variants
cat >"$tmp/variants.js" <<'JS'
var D = require("qore:dbus"), p = new D.QDBusInterface("p.q", "/p", "p.q");
function V(value, type) { return new D.QDBusVariant(value, type); }
function kinds(args, sig) {
    try { var r = p.call("Kinds", args, sig); return r ? r[0] : "ERROR " + p.lastError(); }
    catch (e) { return e.name + ": " + e.message.replace(/^.*?: /, ""); }
}
// The same with a signature and without.
function show(name, value) {
    var typed = kinds([{ k: value }], "a{sv}"), natural = kinds([{ k: value }]);
    if (natural !== typed && natural !== typed.replace(" ('a{sv}')", "")) typed += "  but without a signature " + natural;
    console.log(name, typed.replace(/^a\{sv\}\[k=(.*)\]$/, "$1"));
}
var values = { y: 7, b: true, n: -7, q: 7, i: 7, u: 7, x: 7, t: 7, d: 7, s: "7", o: "/7", g: "a{sv}",
               ay: new Uint8Array([7]), as: ["7"], "a{su}": { a: 7 }, "a{oas}": { "/7": ["7"] }, av: [7, V(7, "y")],
               "(iibay)": [1, 1, true, new Uint8Array(4).buffer] };
console.log("scalars", Object.keys(values).filter(function (t) {
    var got = kinds([{ k: V(values[t], t) }], "a{sv}");
    if (got !== kinds([{ k: V(values[t], t) }])) return true;
    return got !== "a{sv}[k=<" + t + (t === "av" ? "[<i> <y>]" : "") + ">]";
}).join(" ") + " differ");
show("empty as", V([], "as"));
show("empty in a struct", V([[], {}, [[]]], "(asa{su}aas)"));
show("in a dict", V({ a: V(1, "q") }, "a{sv}"));
show("in a variant", V(V(1, "y"), "v"));
show("without a type", V(1));
show("whole", 1);
show("computed", 2.5 * 2);
show("fraction", 1.5);
show("beyond i", 3e9);
show("bytes", new Uint8Array([1]).buffer);
show("array", [1, "x"]);
show("object", { a: true });
show("range", V(300, "y"));
show("text for a number", V("x", "u"));
show("two types", V(1, "ii"));
show("malformed", V(1, "a{"));
show("fd", V(1, "h"));
show("nothing", V(null));
console.log("as an argument", kinds([V(1, "y"), 1]), kinds([V(1, "y"), 1], "vi"));
console.log("not a variant", kinds([V(1, "u")], "u"));
console.log("nor a dict", kinds([V({}, "a{sv}")], "a{sv}"));
console.log("asked back", V(2, "y").variant(), V(2, "y").signature(), "[" + V(1).signature() + V(1, undefined).signature() + "]");
JS
check variants "scalars  differ
empty as <as>
empty in a struct <(asa{su}aas)>
in a dict <a{sv}[a=<q>]>
in a variant <<y>>
without a type <i>
whole <i>
computed <i>
fraction <d>
beyond i <d>
bytes <ay>
array <av[<i> <s>]>
object <a{sv}[a=<b>]>
range TypeError: argument 0 ('a{sv}'): key 'k': 300 is not an integral value in [0, 255] for D-Bus type 'y'
text for a number TypeError: argument 0 ('a{sv}'): key 'k': expected a number for D-Bus type 'u'
two types TypeError: argument 0 ('a{sv}'): key 'k': 'ii' is not one complete D-Bus type
malformed TypeError: argument 0 ('a{sv}'): key 'k': malformed D-Bus signature 'a{' at offset 0
fd TypeError: argument 0 ('a{sv}'): key 'k': unix fds ('h') are not supported
nothing TypeError: argument 0 ('a{sv}'): key 'k': null has no D-Bus form
as an argument <y> i <y> i
not a variant TypeError: argument 0 ('u'): a QDBusVariant fits only the D-Bus type 'v', not 'u'
nor a dict TypeError: argument 0 ('a{sv}'): a QDBusVariant fits only the D-Bus type 'v', not 'a{sv}'
asked back 2 y []" 'bash with-peer variants.js'

# What a served object answers, from a script and from a document of qoreml.
cat >"$tmp/typed.js" <<'JS'
var D = require("qore:dbus"), c = new D.DBusConnection();
function V(value, type) { return new D.QDBusVariant(value, type); }
c.exportObject("/x", { interface: "a.b",
    properties: { P: { type: "a{sv}", get() { return { level: V(2, "y") }; } }, W: { type: "v", value: V(3, "q") } },
    methods: {
        Dict: { out: "a{sv}", call() { return { level: V(2, "y"), size: V([1, 2], "(qq)"), plain: 1 }; } },
        One:  { out: "v", call() { return V(2, "y"); } },
        Bad:  { out: "a{sv}", call() { return { level: V(300, "y") }; } }
    } });
c.registerService("a.b");
setTimeout(function () { exit(0); }, 8000);
JS
cat >"$tmp/typed.qml" <<'QML'
import QtQml
import Qore.DBus
DBusConnection {
    DBusObject {
        path: "/x"; interfaceName: "a.q"
        DBusMethod { name: "Dict"; outSignature: "a{sv}"; call: function () { return { level: new DBusVariant(2, "y") } } }
    }
    property Timer t: Timer { running: true; interval: 8000; onTriggered: Qt.exit(0) }
    Component.onCompleted: registerService("a.q")
}
QML
cat >"$tmp/typed.py" <<'PY'
import dbus, time
from kinds import kind
bus = dbus.SessionBus()
for _ in range(100):
    if bus.name_has_owner("a.b") and bus.name_has_owner("a.q"):
        break
    time.sleep(0.05)
def ask(service, iface, member, *args):
    try:
        print(member, *args, kind(bus.call_blocking(service, "/x", iface, member, "s" * len(args), args)))
    except dbus.DBusException as e:
        print(member, e.get_dbus_message())
for m in ("Dict", "One", "Bad"):
    ask("a.b", "a.b", m)
ask("a.b", "org.freedesktop.DBus.Properties", "Get", "a.b", "P")
ask("a.b", "org.freedesktop.DBus.Properties", "GetAll", "a.b")
ask("a.q", "a.q", "Dict")
PY
check typed-answers "Dict a{sv}[level=<y> plain=<i> size=<(qq)>]
One <y>
Bad Method Bad return value: key 'level': 300 is not an integral value in [0, 255] for D-Bus type 'y'
Get a.b P <a{sv}[level=<y>]>
GetAll a.b a{sv}[P=<a{sv}[level=<y>]> W=<<q>>]
Dict a{sv}[level=<y>]
0 warnings" '"$BIN" typed.js & js=$!
QML_IMPORT_PATH="$ROOT/qml" "$ROOT/qoreml" typed.qml 2>qml.log & qml=$!
python3 typed.py; rc=$?; kill $js $qml; echo "$(wc -l <qml.log) warnings"; exit $rc'

# --- timeout: Slow answers after 400 ms. The timer of 200 ms may be 5 % early.
cat >"$tmp/timeout.js" <<'JS'
var D = require("qore:dbus"), p = new D.QDBusInterface("p.q", "/p", "p.q");
function range(ms) { try { p.setTimeout(ms); return "taken"; } catch (e) { return e.name; } }
console.log("default", p.timeout());
console.log("refused", [0, 0.5, -2, NaN, "x", undefined, 2147483648].map(range).join(" "), p.timeout());
console.log("taken", [2147483647, 200].map(range).join(" "), p.timeout());
var start = Date.now(), r = p.call("Slow"), took = Date.now() - start;
console.log("call", String(r), p.lastErrorName(), took >= 180 && took < 380 ? "in time" : took + " ms");
console.log("the next one", JSON.stringify(p.call("Void")), "[" + p.lastErrorName() + "]");
start = Date.now();
p.callAsync("Slow", [], function (r, err, name) {
    took = Date.now() - start;
    console.log("callAsync", name, took >= 180 && took < 380 ? "in time" : took + " ms");
});
p.setTimeout(-1);
p.callAsync("Slow", [], function (r, err) { console.log("with the default again", "[" + err + "]"); });
// Both late answers have come by then, and are nobody's.
setTimeout(function () { console.log("later", p.call("Kinds", [1])[0]); }, 700);
var none = new D.QDBusInterface("no name", "/p", "p.q");
none.setTimeout(5); none.setInteractiveAuthorizationAllowed(true);
console.log("invalid", none.timeout(), none.isInteractiveAuthorizationAllowed());
JS
check timeout "default -1
refused RangeError RangeError RangeError RangeError RangeError RangeError RangeError -1
taken taken taken 200
call undefined org.freedesktop.DBus.Error.NoReply in time
the next one [] []
invalid -1 false
callAsync org.freedesktop.DBus.Error.NoReply in time
with the default again []
later i" 'bash with-peer timeout.js'

cat >"$tmp/flags.py" <<'PY'
from gi.repository import Gio, GLib
xml = "<node><interface name='f.g'><method name='Asks'><arg type='b' direction='out'/></method><method name='Slow'/></interface></node>"
def call(connection, sender, path, interface, member, args, invocation):
    if member == "Slow":
        return
    flags = invocation.get_message().get_flags()
    invocation.return_value(GLib.Variant("(b)", (bool(flags & Gio.DBusMessageFlags.ALLOW_INTERACTIVE_AUTHORIZATION),)))
bus = Gio.bus_get_sync(Gio.BusType.SESSION)
bus.register_object("/f", Gio.DBusNodeInfo.new_for_xml(xml).interfaces[0], call, None, None)
Gio.bus_own_name_on_connection(bus, "f.g", 0, lambda *a: print("READY", flush=True), None)
GLib.MainLoop().run()
PY
cat >"$tmp/flags.js" <<'JS'
var D = require("qore:dbus"), f = new D.QDBusInterface("f.g", "/f", "f.g");
console.log("default", f.isInteractiveAuthorizationAllowed(), f.call("Asks")[0]);
f.setInteractiveAuthorizationAllowed(true);
console.log("allowed", f.isInteractiveAuthorizationAllowed(), f.call("Asks")[0]);
console.log("an error", String(f.call("No")), f.lastErrorName(), "- then", f.call("Asks")[0], "[" + f.lastErrorName() + "]");
f.setTimeout(100);
console.log("too late", String(f.call("Slow")), f.lastErrorName());
f.setTimeout(-1);
f.callAsync("Asks", [], function (r) { console.log("async", r[0]); });
f.setInteractiveAuthorizationAllowed(false);
console.log("taken back", f.call("Asks")[0], "[" + f.lastErrorName() + "]");
JS
check flags "default false false
allowed true true
an error undefined org.freedesktop.DBus.Error.UnknownMethod - then true []
too late undefined org.freedesktop.DBus.Error.NoReply
taken back false []
async true" 'sed s/peer.py/flags.py/ with-peer >with-flags; bash with-flags flags.js'

# --- sender: two peers that call at the same time
cat >"$tmp/sender.js" <<'JS'
var D = require("qore:dbus"), c = new D.DBusConnection(), notes = [];
var bus = new D.QDBusInterface("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus");
function who() { var m = o.message(); return m ? m.service() : "nobody"; }
var o = c.exportObject("/x", { interface: "a.b",
    properties: {
        P: { type: "s", get() { var m = o.message(); return m ? m.member() + " " + m.service() : "nobody"; },
             set(v) { notes.push("set by " + who()); } }
    },
    methods: {
        Who:   { out: "s", call: who },
        All:   { in: "sa{sv}", out: "s", call() { var m = o.message(); return [m.path(), m.interface(), m.member(), m.signature()].join(" "); } },
        Uid:   { out: "u", call() { return bus.call("GetConnectionUnixUser", [who()], "s")[0]; } },
        Later: { out: "s", async: true, call(reply) {
            var m = o.message();
            setTimeout(function () { gc(); reply.resolve(m.service() + " " + who()); }, 150);
        } },
        Throws: { call() { throw "refused"; } },
        Inner: { out: "s", call: who },
        // A call within a call: to itself, which does not leave the process.
        Outer: { out: "as", call() {
            var self = new D.QDBusInterface(c.baseService(), "/x", "a.b");
            var inner = self.call("Inner")[0];
            o.propertiesChanged(["P"]);
            return [inner === c.baseService() ? "itself" : inner, who()];
        } },
        Notes: { out: "as", call() { return notes.concat(["outside " + outside]); } },
        Quit:  { call() { setTimeout(function () { exit(0); }, 50); } }
    } });
c.exportObject("/", { objectManager: true });
var outside = who();
c.registerService("a.b");
JS
cat >"$tmp/sender.py" <<'PY'
import dbus, sys, threading, time
def client(name, lines):
    bus = dbus.bus.BusConnection(dbus.bus.BusConnection.TYPE_SESSION)
    me = bus.get_unique_name()
    for _ in range(100):
        if bus.name_has_owner("a.b"):
            break
        time.sleep(0.05)
    def ask(member, *args, iface="a.b", sig="", path="/x"):
        try:
            r = bus.call_blocking("a.b", path, iface, member, sig, args, timeout=5)
        except dbus.DBusException as e:
            r = e.get_dbus_message()
        r = r if isinstance(r, str) else repr(r) if isinstance(r, dict) else " ".join(map(str, r)) if isinstance(r, list) else str(r)
        lines.append(member + ": " + r.replace(me, "me"))
        return r
    together.wait()
    for _ in range(20):
        ask("Who")
    ask("Later")
    ask("Throws")
    ask("Outer")
    if name == "one":
        props = "org.freedesktop.DBus.Properties"
        ask("All", "x", dbus.Dictionary({}, signature="sv"), sig="sa{sv}")
        lines.append("Uid: " + str(bus.call_blocking("a.b", "/x", "a.b", "Uid", "", ()) == __import__("os").getuid()))
        ask("Get", "a.b", "P", iface=props, sig="ss")
        ask("Set", "a.b", "P", dbus.String("v"), iface=props, sig="ssv")
        r = bus.call_blocking("a.b", "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", "", ())
        lines.append("Managed: " + str(r["/x"]["a.b"]["P"]).replace(me, "me"))
        ask("Notes")
together, one, two = threading.Barrier(2), [], []
t = threading.Thread(target=client, args=("two", two)); t.start(); client("one", one); t.join()
print("two", *sorted(set(two)), sep="\n")
print("one", *dict.fromkeys(one), sep="\n")
dbus.SessionBus().call_blocking("a.b", "/x", "a.b", "Quit", "", ())
PY
check sender "two
Later: me nobody
Outer: itself me
Throws: refused
Who: me
one
Who: me
Later: me nobody
Throws: refused
Outer: itself me
All: /x a.b All sa{sv}
Uid: True
Get: Get me
Set: None
Managed: GetManagedObjects me
Notes: set by me outside nobody" '"$BIN" sender.js & python3 sender.py; wait'

# The getter for propertiesChanged() has nobody to answer; and a document of qoreml.
cat >"$tmp/signals.js" <<'JS'
var D = require("qore:dbus"), c = new D.DBusConnection(), p = new D.QDBusInterface("p.q", "/p", "p.q");
var owner = new D.QDBusInterface("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus").call("GetNameOwner", ["p.q"])[0];
function note(door) {
    return function (args, path, m) {
        console.log(door, path, m.service() === owner, m.path(), m.interface(), m.member(), "[" + m.signature() + "]", arguments.length);
    };
}
p.subscribe("Sig", note("iface"));
c.subscribe("", "", "p.q", "Sig", note("conn"));
var o = c.exportObject("/x", { interface: "a.b", properties: {
    P: { type: "s", get() { return o.message() ? "somebody" : "nobody"; } } } });
c.subscribe("", "/x", "org.freedesktop.DBus.Properties", "PropertiesChanged", function (args, path, m) {
    console.log("changed", args[1].P, m.service() === c.baseService());
    exit(0);
});
p.callAsync("Emit", [], function () { setTimeout(function () { o.propertiesChanged(); }, 100); });
JS
check signals "changed nobody true
conn /p true /p p.q Sig [] 3
iface /p true /p p.q Sig [] 3" 'set -o pipefail; bash with-peer signals.js | LC_ALL=C sort'

cat >"$tmp/sender.qml" <<'QML'
import QtQml
import Qore.DBus
DBusConnection {
    DBusObject {
        id: o; path: "/x"; interfaceName: "a.q"
        DBusMethod { name: "Who"; outSignature: "s"; call: function () { return o.message().service() } }
        DBusMethod { name: "Quit"; call: function () { bye.start() } }
    }
    property Timer bye: Timer { id: bye; interval: 50; onTriggered: { console.log(o.message()); Qt.exit(0) } }
    Component.onCompleted: registerService("a.q")
}
QML
cat >"$tmp/sender-qml.py" <<'PY'
import dbus, time
bus = dbus.SessionBus()
for _ in range(100):
    if bus.name_has_owner("a.q"):
        break
    time.sleep(0.05)
print(bus.call_blocking("a.q", "/x", "a.q", "Who", "", ()) == bus.get_unique_name(), flush=True)
bus.call_blocking("a.q", "/x", "a.q", "Quit", "", ())
PY
check sender-qml "True
null" 'QML_IMPORT_PATH="$ROOT/qml" "$ROOT/qoreml" sender.qml 2>&1 & python3 sender-qml.py; wait $!'

# --- emits: what a python peer hears, and what is refused
cat >"$tmp/emits.js" <<'JS'
var D = require("qore:dbus"), V = D.QDBusVariant, c = new D.DBusConnection();
function refused(what, f) { try { f(); console.log(what, "- taken"); } catch (e) { console.log(what, "-", e.name + ":", e.message); } }
function exporting(what, signals) { refused(what, function () { c.exportObject("/bad", { interface: "a.b", signals: signals }); }); }
var o = c.exportObject("/x", { interface: "a.b",
    signals: { Alarm: "su", Gone: "", Typed: "va{sv}", List: "as", Bytes: "ay(sq)", Added: "oa{sa{sv}}" },
    methods: { Go: { out: "s", call() {
        o.emitSignal("Alarm", ["too hot", 90]);
        o.emitSignal("Gone");
        o.emitSignal("Gone", []);
        o.emitSignal("Typed", [new V(2, "y"), { n: 1, q: new V(3, "q") }]);
        o.emitSignal("List", [["a", "b"]]);
        o.emitSignal("Bytes", [new Uint8Array([1, 2]), ["s", 5]]);
        o.emitSignal("Added", ["/x/1", { "a.c": { P: 1 } }]);
        only.emitSignal("Single", "one");
        setTimeout(function () { o.emitSignal("Alarm", ["later", 1]); left(); }, 50);
        return "answer";
    } } } });
var only = c.exportObject("/only", { interface: "a.only", signals: { Single: "s" } });
refused("unknown", function () { o.emitSignal("Other", []); });
refused("too few", function () { o.emitSignal("Alarm", ["x"]); });
refused("for none", function () { o.emitSignal("Gone", [1]); });
refused("wrong type", function () { o.emitSignal("Alarm", ["x", -1]); });
refused("null", function () { o.emitSignal("Typed", [1, { k: null }]); });
exporting("name", { "a-b": "s" });
exporting("signature", { S: "a{" });
exporting("fd", { S: "h" });
exporting("no text", { S: ["s"] });
exporting("an array", ["S"]);
exporting("nothing", {});
new D.QDBusInterface(c.baseService(), "/x", "a.b").subscribe("Alarm", function (args) { console.log("own subscriber", JSON.stringify(args)); });
// An object that was taken back sends nothing and says nothing.
function left() {
    o.unregister();
    refused("after unregister()", function () { o.emitSignal("Alarm", ["nobody", 1]); });
    only.emitSignal("Single", ["end"]);
    setTimeout(function () { exit(0); }, 200);
}
c.registerService("a.b");
JS
cat >"$tmp/emits.py" <<'PY'
import sys, time, dbus, dbus.mainloop.glib
from gi.repository import Gio, GLib
dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus, loop = dbus.SessionBus(), GLib.MainLoop()
service, where, single = sys.argv[1:4]
def show(v):
    if isinstance(v, dict):
        return "{" + " ".join(sorted(str(k) + "=" + show(x) for k, x in v.items())) + "}"
    if isinstance(v, (list, tuple)):
        return type(v).__name__ + "[" + " ".join(map(show, v)) + "]"
    return type(v).__name__ + ":" + str(int(v) if isinstance(v, int) else v)
def heard(*args, message):
    print(message.get_path(), message.get_interface(), message.get_member(), "(" + message.get_signature() + ")", *map(show, args), flush=True)
    if args == ("end",):
        loop.quit()
for _ in range(100):
    if bus.name_has_owner(service):
        break
    time.sleep(0.05)
for i in ("a.b", "a.only"):
    bus.add_signal_receiver(heard, dbus_interface=i, message_keyword="message")
for path in (where, single):
    xml = bus.call_blocking(service, path, "org.freedesktop.DBus.Introspectable", "Introspect", "", ())
    for i in Gio.DBusNodeInfo.new_for_xml(xml).interfaces:
        for s in sorted(i.signals, key=lambda s: s.name):
            print("declares", i.name, s.name + "(" + "".join(a.signature for a in s.args) + ")")
def answered(*r):
    print("->", *r, flush=True)
bus.call_async(service, where, "a.b", "Go", "", (), answered, print)
GLib.timeout_add(8000, loop.quit)
loop.run()
PY
check emits 'declares a.b Added(oa{sa{sv}})
declares a.b Alarm(su)
declares a.b Bytes(ay(sq))
declares a.b Gone()
declares a.b List(as)
declares a.b Typed(va{sv})
declares a.only Single(s)
/x a.b Alarm (su) String:too hot UInt32:90
/x a.b Gone ()
/x a.b Gone ()
/x a.b Typed (va{sv}) Byte:2 {n=Int32:1 q=UInt16:3}
/x a.b List (as) Array[String:a String:b]
/x a.b Bytes (ay(sq)) Array[Byte:1 Byte:2] Struct[String:s UInt16:5]
/x a.b Added (oa{sa{sv}}) ObjectPath:/x/1 {a.c={P=Int32:1}}
/only a.only Single (s) String:one
-> answer
/x a.b Alarm (su) String:later UInt32:1
/only a.only Single (s) String:end
== the service
unknown - TypeError: DBusObject.emitSignal: no signal Other
too few - TypeError: DBusObject.emitSignal: Alarm(su): 1 argument(s) for 2 type(s)
for none - TypeError: DBusObject.emitSignal: Gone(): 1 argument(s) for 0 type(s)
wrong type - TypeError: DBusObject.emitSignal: Alarm(su): argument 1 ('"'u'"'): -1 is not an integral value in [0, 4294967295] for D-Bus type '"'u'"'
null - TypeError: DBusObject.emitSignal: Typed(va{sv}): argument 1 ('"'"'a{sv}'"'"'): key '"'"'k'"'"': null has no D-Bus form
name - TypeError: DBusConnection.exportObject: /bad: '"'"'a-b'"'"' is not a valid D-Bus signal name
signature - TypeError: DBusConnection.exportObject: /bad: signal S signature: malformed D-Bus signature '"'"'a{'"'"' at offset 0
fd - TypeError: DBusConnection.exportObject: /bad: signal S signature: unix fds ('"'"'h'"'"') are not supported
no text - TypeError: DBusConnection.exportObject: signal S: must be a signature string ("" for no arguments)
an array - TypeError: DBusConnection.exportObject: descriptor.signals must be an object { SignalName: "signature" }
nothing - TypeError: DBusConnection.exportObject: /bad: no methods, properties or signals to export
own subscriber ["too hot",90]
after unregister() - taken
own subscriber ["later",1]' '"$BIN" emits.js >service.out & python3 emits.py a.b /x /only; rc=$?; wait; echo "== the service"; cat service.out; exit $rc'

cat >"$tmp/emits.qml" <<'QML'
import QtQml
import Qore.DBus
DBusConnection {
    id: bus
    property var o
    property Timer end: Timer { interval: 50; onTriggered: { bus.o.emitSignal("Single", ["end"]); bye.start() } }
    property Timer bye: Timer { id: bye; interval: 200; onTriggered: Qt.exit(0) }
    Component.onCompleted: {
        o = exportObject("/q", { interface: "a.b", signals: { Single: "s", Level: "v" },
            methods: { Go: { call: function () { bus.o.emitSignal("Level", [new DBusVariant(4, "y")]); bus.end.start() } } } })
        registerService("a.q")
    }
}
QML
check emits-qml 'declares a.b Level(v)
declares a.b Single(s)
declares a.b Level(v)
declares a.b Single(s)
/q a.b Level (v) Byte:4
->
/q a.b Single (s) String:end' 'QML_IMPORT_PATH="$ROOT/qml" "$ROOT/qoreml" emits.qml 1>&2 & python3 emits.py a.q /q /q; rc=$?; wait $! || exit; exit $rc'

# --- buses: there is no system bus here, and nothing may look for another one
cat >"$tmp/buses.js" <<'JS'
var D = require("qore:dbus");
var typo = new D.DBusConnection("System");
console.log("typo", typo.isConnected(), typo.lastError());
var i = new D.QDBusInterface("a.b", "/x", "a.b", "sytem");
console.log("typo", i.isValid(), i.lastError());
var c = new D.DBusConnection("session"), peer = new D.DBusConnection("session");
function M() { return "x"; }
var o = c.exportObject("/x", { interface: "a.b", methods: { M: { out: "s", call: M } } });
try { peer.exportObject("/x", { interface: "a.b", methods: { M: { out: "s", call: M } } }); }
catch (e) { console.log(e.message); }
c.bus = "system";
o.unregister();
// The path is free again: it was unregistered where it had been registered.
var again = peer.exportObject("/x", { interface: "a.b", methods: { M: { out: "s", call: M } } });
console.log("free again", again.isRegistered());
again.unregister();
JS
check buses "typo false 'System' is not a bus: use \"session\" or \"system\"
typo false 'sytem' is not a bus: use \"session\" or \"system\"
DBusConnection.exportObject: /x: the path is taken
free again true" 'DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent "$BIN" buses.js'

cat >"$tmp/system.js" <<'JS'
var c = new (require("qore:dbus").DBusConnection)("system");
console.log("system", c.isConnected());
JS
check system-only "system true
0" 'export DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS DBUS_SESSION_BUS_ADDRESS="unixexec:path=/bin/sh,argv1=-c,argv2=touch%20opened"
"$BIN" system.js; [ -e opened ] && echo "opened a session bus" || echo 0'

# --- tree
cat >"$tmp/tree.js" <<'JS'
var D = require("qore:dbus"), c = new D.DBusConnection(), other = new D.DBusConnection();
function thing(n) { return { interface: "a.b", properties: { N: { type: "u", value: n } } }; }
c.exportObject("/x", { objectManager: true });
c.exportObject("/x/one", thing(1));
other.exportObject("/x/two/deep", thing(2));
other.exportObject("/xy", thing(3));
c.registerService("a.b");
setTimeout(function () { exit(0); }, 3000);
JS
cat >"$tmp/tree.py" <<'PY'
import dbus, time, xml.etree.ElementTree as ET
bus = dbus.SessionBus()
while not bus.name_has_owner("a.b"):
    time.sleep(0.05)
node = ET.fromstring(bus.call_blocking("a.b", "/x", "org.freedesktop.DBus.Introspectable", "Introspect", "", []))
print("children", [n.get("name") for n in node.findall("node")])
print("managers", [i.get("name") for i in node.findall("interface")].count("org.freedesktop.DBus.ObjectManager"))
print("managed", sorted(map(str, bus.call_blocking("a.b", "/x", "org.freedesktop.DBus.ObjectManager",
                                                   "GetManagedObjects", "", []))))
PY
check tree "children ['one', 'two']
managers 1
managed ['/x/one', '/x/two/deep']" '"$BIN" tree.js & python3 tree.py; kill $!'

# --- the QML face: a changed path only warns
cat >"$tmp/late.qml" <<'QML'
import QtQml
import Qore.DBus
DBusConnection {
    DBusObject {
        id: o; path: "/x"; interfaceName: "a.b"
        DBusMethod { name: "M"; call: function () {} }
    }
    property Timer t: Timer {
        running: true; interval: 1
        onTriggered: { o.path = "/y"; console.log(o.registered); o.unregister(); o.path = "/z"; Qt.exit(0) }
    }
}
QML
check late "true
1 warning" '"$BIN" late.qml 2>late.log; rc=$?
echo "$(grep -c "DBusObject: a new path has no effect" late.log) warning"; exit $rc'

wait
cat "$tmp"/*.fail 2>/dev/null && fail=1
[ $fail = 0 ] && echo "ok: the D-Bus binding answers, calls and lets go as it should"
exit $fail
