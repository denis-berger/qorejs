#!/usr/bin/env python3
"""
Minimal D-Bus session-bus server for dosjs roundtrip tests.

Service:   io.dosjs.Test
Object:    /io/dosjs/Test
Interface: io.dosjs.Test

Methods:
  Hello(name: s)         -> s   "Hello, {name}!"
  Add(a: i, b: i)        -> i   a + b
  Echo(value: v)         -> v   returns value unchanged
  Negate(v: b)           -> b   boolean not
  Range(n: i)            -> ai  [0, 1, ..., n-1]
  Info()                 -> a{sv}  {"version": "1.0", "count": 42}
  EmitGreeting(name: s)         emits Greeting(message) signal
  RaiseFault()                  raises a D-Bus error

Signals:
  Greeting(message: s)

Prints "ready" to stdout once registered, then runs the GLib main loop.
"""

import os
import sys
import signal
import dbus
import dbus.service
import dbus.mainloop.glib
from gi.repository import GLib

BUS_NAME  = "io.dosjs.Test"
OBJ_PATH  = "/io/dosjs/Test"
INTERFACE = "io.dosjs.Test"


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

    @dbus.service.method(INTERFACE)
    def RaiseFault(self):
        raise dbus.DBusException(
            "Test error from RaiseFault",
            name="io.dosjs.Test.Error",
        )


def main():
    # Die if parent process (the dosjs test) exits unexpectedly.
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
