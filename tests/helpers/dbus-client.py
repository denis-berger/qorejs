#!/usr/bin/env python3
"""
D-Bus client for the qorejs service-side export test (test-dbus-export.js).

Connects to the session bus and exercises the object exported by the qorejs
side (tests/helpers/dbus-server.py is the INVERSE test: python server, JS
client). Building the dbus.Interface proxy introspects the object, so a
broken introspection XML from the qorejs side fails loudly here.

Usage: dbus-client.py <service> <path> <interface> [decl]

Default mode asserts the imperative-export methods; "decl" asserts the one
method from the declarative QML fixture; "props" asserts served properties
(Get/GetAll types, read-only and writable Set, Introspect, PropertiesChanged);
"tree" asserts an ObjectManager root (GetManagedObjects with typed props) and
container-typed methods (a{sv} in, ay in/out) — the BlueZ GATT app shape;
"async" asserts delayed replies (resolve later, via a Promise, reject, bad
value, first answer wins, synchronous throw, dropped handle). Prints one "PASS <name>" line per
assertion; exits nonzero on any failure.
"""

import sys

import dbus

def check(name, cond, detail=""):
    if cond:
        print(f"PASS {name}", flush=True)
    else:
        print(f"FAIL {name} {detail}", flush=True)
        sys.exit(1)


def expect_error(name, fn, dbus_name):
    try:
        fn()
    except dbus.DBusException as e:
        check(name, e.get_dbus_name() == dbus_name,
              f"got {e.get_dbus_name()}")
        return
    check(name, False, "no exception raised")


def props(service, path, interface):
    import dbus.mainloop.glib
    from gi.repository import GLib

    bus = dbus.SessionBus(mainloop=dbus.mainloop.glib.DBusGMainLoop())
    obj = bus.get_object(service, path)
    p = dbus.Interface(obj, "org.freedesktop.DBus.Properties")

    a = p.GetAll(interface)
    check("getall-keys", sorted(a.keys()) ==
          ["Count", "Flag", "ManufacturerData", "Power", "Type", "Uuids"],
          f"got {sorted(a.keys())}")
    check("type-s", a["Type"] == "broadcast" and isinstance(a["Type"], dbus.String),
          f"got {a['Type']!r}")
    check("count-q", a["Count"] == 0 and isinstance(a["Count"], dbus.UInt16),
          f"got {a['Count']!r}")
    check("uuids-as", list(a["Uuids"]) == ["180d", "fff0"], f"got {a['Uuids']!r}")
    md = a["ManufacturerData"]
    check("mfg-a{qv}-ay", list(md.keys()) == [65535]
          and isinstance(list(md.keys())[0], dbus.UInt16)
          and bytes(md[65535]) == b"\x01\x02\x03", f"got {md!r}")
    check("flag-b", a["Flag"] is not None and bool(a["Flag"]) and
          isinstance(a["Flag"], dbus.Boolean), f"got {a['Flag']!r}")
    check("get-count", p.Get(interface, "Count") == 0)

    expect_error("set-readonly", lambda: p.Set(interface, "Count", dbus.UInt16(5)),
                 "org.freedesktop.DBus.Error.PropertyReadOnly")
    p.Set(interface, "Power", dbus.Int16(-5))
    check("set-writable", p.Get(interface, "Power") == -5)
    check("introspect-readwrite",
          '<property name="Power" type="n" access="readwrite"/>' in
          obj.Introspect(dbus_interface="org.freedesktop.DBus.Introspectable"))
    expect_error("get-unknown", lambda: p.Get(interface, "Nope"),
                 "org.freedesktop.DBus.Error.UnknownProperty")

    xml = obj.Introspect(dbus_interface="org.freedesktop.DBus.Introspectable")
    check("introspect-property",
          '<property name="ManufacturerData" type="a{qv}" access="read"/>' in xml
          and 'interface name="org.freedesktop.DBus.Properties"' in xml)

    got = []
    loop = GLib.MainLoop()
    def changed(iface, chg, inval):
        got.append((str(iface), dict(chg), list(inval)))
        loop.quit()
    bus.add_signal_receiver(changed, "PropertiesChanged",
                            "org.freedesktop.DBus.Properties", None, path)
    dbus.Interface(obj, interface).Bump()
    GLib.timeout_add(2000, loop.quit)
    loop.run()
    check("properties-changed", got == [(interface, {"Count": 1}, [])], f"got {got!r}")


def tree(service, root):
    bus = dbus.SessionBus()
    om = dbus.Interface(bus.get_object(service, root), "org.freedesktop.DBus.ObjectManager")
    objs = om.GetManagedObjects()
    paths = sorted(str(p) for p in objs.keys())
    check("om-paths", paths == [root + "/service0", root + "/service0/char0"], f"got {paths}")
    ch = objs[dbus.ObjectPath(root + "/service0/char0")]["org.bluez.GattCharacteristic1"]
    check("om-typed-props", isinstance(ch["Service"], dbus.ObjectPath)
          and list(ch["Flags"]) == ["read", "write"], f"got {dict(ch)!r}")
    sv = objs[dbus.ObjectPath(root + "/service0")]["org.bluez.GattService1"]
    check("om-service", bool(sv["Primary"]) and sv["UUID"].endswith("fff0-0000-1000-8000-00805f9b34fb"))

    chr_ = dbus.Interface(bus.get_object(service, root + "/service0/char0"),
                          "org.bluez.GattCharacteristic1")
    v = chr_.ReadValue({"offset": dbus.UInt16(2),
                        "device": dbus.ObjectPath("/org/bluez/hci0/dev_AA")})
    check("readvalue-ay", bytes(v) == b"\x07\x08", f"got {v!r}")
    chr_.WriteValue(dbus.ByteArray(b"\x01\x02"), {"type": "request"})
    check("writevalue", True)
    xml = bus.get_object(service, root).Introspect(
        dbus_interface="org.freedesktop.DBus.Introspectable")
    check("om-introspect", 'interface name="org.freedesktop.DBus.ObjectManager"' in xml)


def async_(service, path, interface):
    bus = dbus.SessionBus()
    iface = dbus.Interface(bus.get_object(service, path), interface)
    r = iface.Later(dbus.UInt32(21), timeout=5)
    check("async-resolve-later", r == 42 and isinstance(r, dbus.UInt32), f"got {r!r}")
    r = iface.ViaPromise(dbus.UInt32(1), timeout=5)
    check("async-via-promise", r == 2, f"got {r!r}")
    r = iface.Pair(timeout=5)
    check("async-multi-out", list(r) == ["a", 7], f"got {r!r}")
    expect_error("async-reject", lambda: iface.LaterFail(timeout=5),
                 "io.qorejs.Error.Rejected")
    expect_error("async-dbus-error-object", lambda: iface.ErrorObject(timeout=5),
                 "org.bluez.Error.Canceled")
    expect_error("async-bad-value", lambda: iface.BadValue(timeout=5),
                 "org.freedesktop.DBus.Error.InvalidArgs")
    r = iface.Twice(timeout=5)
    check("async-first-answer-wins", r == 1, f"got {r!r}")
    expect_error("async-sync-throw", lambda: iface.Throws(timeout=5),
                 "io.qorejs.Error.JsError")
    expect_error("async-dropped", lambda: iface.Dropped(timeout=8),
                 "io.qorejs.Error.NoReply")


def main():
    service, path, interface = sys.argv[1], sys.argv[2], sys.argv[3]
    mode = sys.argv[4] if len(sys.argv) > 4 else "main"

    if mode == "props":
        props(service, path, interface)
        return
    if mode == "tree":
        tree(service, path)
        return
    if mode == "async":
        async_(service, path, interface)
        return

    bus = dbus.SessionBus()
    obj = bus.get_object(service, path)
    iface = dbus.Interface(obj, interface)

    if mode == "decl":
        r = iface.Hello("world")
        check("decl-hello", r == "hello world", f"got {r!r}")
        return

    iface.Ping()
    check("ping", True)

    r = iface.Add(40, 2)
    check("add-value", r == 42, f"got {r!r}")
    check("add-type", isinstance(r, dbus.UInt32), f"type {type(r).__name__}")

    r = iface.Name()
    check("name", r == "qorejs", f"got {r!r}")

    dev = dbus.ObjectPath("/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF")
    r = iface.Device(dev)
    check("device-path", r == dev, f"got {r!r}")
    check("device-type", isinstance(r, dbus.ObjectPath), f"type {type(r).__name__}")

    r = iface.VariantEcho(dbus.Int32(7))
    check("variant-echo", r == 7, f"got {r!r}")

    expect_error("fail-named-error",
                 lambda: iface.Fail(), "io.qorejs.Error.Rejected")
    expect_error("boom-js-throw",
                 lambda: iface.Boom(), "io.qorejs.Error.JsError")


if __name__ == "__main__":
    main()
