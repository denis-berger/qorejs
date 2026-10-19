#!/usr/bin/env python3
"""
Minimal D-Bus session-bus server for qorejs roundtrip tests.

Service:   io.qorejs.Test
Object:    /io/qorejs/Test
Interface: io.qorejs.Test

Methods:
  Hello(name: s)         -> s   "Hello, {name}!"
  Add(a: i, b: i)        -> i   a + b
  Echo(value: v)         -> v   returns value unchanged
  Negate(v: b)           -> b   boolean not
  Range(n: i)            -> ai  [0, 1, ..., n-1]
  Info()                 -> a{sv}  {"version": "1.0", "count": 42}
  EmitGreeting(name: s)         emits Greeting(message) signal
  RaiseFault()                  raises a D-Bus error
  Describe(any...)       -> s   "<wire signature>|<args as JSON>" (typed calls)
  Blobs()                -> aay as   ([b"ab", b"\\x00\\xff"], ["x", "y"])

Signals:
  Greeting(message: s)

Prints "ready" to stdout once registered, then runs the GLib main loop.
"""

import json
import os
import sys
import signal
import dbus
import dbus.service
import dbus.mainloop.glib
from gi.repository import GLib

BUS_NAME  = "io.qorejs.Test"
OBJ_PATH  = "/io/qorejs/Test"
INTERFACE = "io.qorejs.Test"


class TestService(dbus.service.Object):
    def __init__(self, bus):
        super().__init__(bus, OBJ_PATH)

    @dbus.service.method(INTERFACE, in_signature="s", out_signature="s")
    def Hello(self, name):
        return f"Hello, {name}!"

    @dbus.service.method(INTERFACE, in_signature="ii", out_signature="i")
    def Add(self, a, b):
        return int(a) + int(b)

    @dbus.service.method(INTERFACE, in_signature="v", out_signature="v")
    def Echo(self, value):
        return value

    @dbus.service.method(INTERFACE, in_signature="b", out_signature="b")
    def Negate(self, v):
        return not bool(v)

    @dbus.service.method(INTERFACE, in_signature="i", out_signature="ai")
    def Range(self, n):
        return list(range(int(n)))

    @dbus.service.method(INTERFACE, in_signature="", out_signature="a{sv}")
    def Info(self):
        return {"version": "1.0", "count": dbus.Int32(42)}

    @dbus.service.method(INTERFACE, in_signature="s")
    def EmitGreeting(self, name):
        self.Greeting(f"Hello, {name}!")

    @dbus.service.signal(INTERFACE, signature="s")
    def Greeting(self, message):
        pass

    # No in_signature: accepts any arguments, so a test can see exactly what
    # signature and values went over the wire. dbus-python keeps the wire
    # types (Int32, UInt16, Array.signature ...), so the signature is rebuilt
    # from them (message_keyword cannot be combined with *args).
    @dbus.service.method(INTERFACE, out_signature="s")
    def Describe(self, *args):
        codes = [(dbus.Byte, "y"), (dbus.Boolean, "b"), (dbus.Int16, "n"),
                 (dbus.UInt16, "q"), (dbus.Int32, "i"), (dbus.UInt32, "u"),
                 (dbus.Int64, "x"), (dbus.UInt64, "t"), (dbus.Double, "d"),
                 (dbus.ObjectPath, "o"), (dbus.Signature, "g"), (dbus.String, "s")]

        def sig(v):
            if getattr(v, "variant_level", 0):
                return "v"
            if isinstance(v, dbus.Dictionary):
                return "a{" + v.signature + "}"
            if isinstance(v, dbus.Array):
                return "a" + v.signature
            if isinstance(v, dbus.Struct):
                return "(" + "".join(sig(x) for x in v) + ")"
            for t, c in codes:
                if isinstance(v, t):
                    return c
            return "?"

        def plain(v):
            if isinstance(v, dict):
                return {str(k): plain(x) for k, x in v.items()}
            if isinstance(v, (list, tuple)):
                return [plain(x) for x in v]
            if isinstance(v, dbus.Boolean):
                return bool(v)
            if isinstance(v, (dbus.String, dbus.ObjectPath, dbus.Signature)):
                return str(v)
            if isinstance(v, float):
                return float(v)
            return int(v)
        return "".join(sig(a) for a in args) + "|" + json.dumps(plain(args), separators=(",", ":"))

    @dbus.service.method(INTERFACE, out_signature="aayas")
    def Blobs(self):
        return ([dbus.ByteArray(b"ab"), dbus.ByteArray(b"\x00\xff")], ["x", "y"])

    @dbus.service.method(INTERFACE, out_signature="ynq")
    def Small(self):
        return (dbus.Byte(200), dbus.Int16(-5), dbus.UInt16(65000))

    @dbus.service.method(INTERFACE)
    def RaiseFault(self):
        raise dbus.DBusException(
            "Test error from RaiseFault",
            name="io.qorejs.Test.Error",
        )


def main():
    # Die if parent process (the qorejs test) exits unexpectedly.
    try:
        import ctypes
        libc = ctypes.CDLL("libc.so.6", use_errno=True)
        PR_SET_PDEATHSIG = 1
        SIGTERM = 15
        libc.prctl(PR_SET_PDEATHSIG, SIGTERM)
        # Race: parent may have died between fork and prctl — check now.
        if os.getppid() == 1:
            sys.exit(0)
    except Exception:
        pass  # non-Linux or prctl unavailable — best-effort

    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)

    session_bus = dbus.SessionBus()
    name = dbus.service.BusName(BUS_NAME, session_bus)
    service = TestService(session_bus)

    loop = GLib.MainLoop()
    signal.signal(signal.SIGTERM, lambda *_: loop.quit())
    signal.signal(signal.SIGINT,  lambda *_: loop.quit())

    print("ready", flush=True)

    loop.run()


if __name__ == "__main__":
    main()
