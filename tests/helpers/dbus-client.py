#!/usr/bin/env python3
"""
D-Bus client for the qorejs service-side export test (test-dbus-export.js).

Connects to the session bus and exercises the object exported by the qorejs
side (tests/helpers/dbus-server.py is the INVERSE test: python server, JS
client). Building the dbus.Interface proxy introspects the object, so a
broken introspection XML from the qorejs side fails loudly here.

Usage: dbus-client.py <service> <path> <interface> [decl]

Default mode asserts the imperative-export methods; "decl" asserts the one
method from the declarative QML fixture. Prints one "PASS <name>" line per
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


def main():
    service, path, interface = sys.argv[1], sys.argv[2], sys.argv[3]
    mode = sys.argv[4] if len(sys.argv) > 4 else "main"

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
