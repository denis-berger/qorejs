#!/usr/bin/env python3
# A stand-in for avahi-daemon's D-Bus API, just enough for remote-shared.js
# announceMdns and resolveMdns (test-mdns-restart.sh). Owns org.freedesktop.Avahi on the bus
# in DBUS_SESSION_BUS_ADDRESS and appends one line per call to <log>:
#   add <iface> <proto> <name> <port>   reset   commit
# SIGUSR1 plays a host-name change: Server StateChanged 1 (registering), then
# 2 (running). FAKE_AVAHI_STATE=1 starts it "registering" (2 after 1 s).
# Group paths restart at /Client1/EntryGroup1 on every run, as a restarted
# Avahi may hand out a path an older instance used.
import os
import signal
import sys

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

AVAHI = "org.freedesktop.Avahi"
log_path = sys.argv[1]


def note(line):
    with open(log_path, "a") as f:
        f.write(line + "\n")


class Group(dbus.service.Object):
    @dbus.service.method(AVAHI + ".EntryGroup", in_signature="iiussssqaay")
    def AddService(self, iface, proto, flags, name, type_, domain, host, port, txt):
        note("add %d %d %s %d" % (iface, proto, name, port))

    @dbus.service.method(AVAHI + ".EntryGroup")
    def Commit(self):
        note("commit")
        GLib.idle_add(lambda: self.StateChanged(2, "") and False)

    @dbus.service.method(AVAHI + ".EntryGroup")
    def Reset(self):
        note("reset")

    @dbus.service.signal(AVAHI + ".EntryGroup", signature="is")
    def StateChanged(self, state, error):
        pass


class Server(dbus.service.Object):
    def __init__(self, bus):
        super().__init__(bus, "/")
        self.bus = bus
        self.n = 0
        self.state = int(os.environ.get("FAKE_AVAHI_STATE", "2"))

    @dbus.service.method(AVAHI + ".Server", out_signature="o")
    def EntryGroupNew(self):
        self.n += 1
        path = "/Client1/EntryGroup%d" % self.n
        Group(self.bus, path)
        return dbus.ObjectPath(path)

    @dbus.service.method(AVAHI + ".Server", out_signature="i")
    def GetState(self):
        return self.state

    @dbus.service.method(AVAHI + ".Server", in_signature="s", out_signature="s")
    def GetAlternativeServiceName(self, name):
        return name + " #2"

    # FAKE_AVAHI_HOSTNAME: the host name Avahi answers for — a rename
    # ("cm4-2.local") when it differs from the device's own.
    @dbus.service.method(AVAHI + ".Server", out_signature="s")
    def GetHostNameFqdn(self):
        return os.environ.get("FAKE_AVAHI_HOSTNAME", "")

    # FAKE_AVAHI_RESOLVE="<port> <txt>...": what every ResolveService answers,
    # at 127.0.0.1 — the client side, and what an impostor could announce.
    @dbus.service.method(AVAHI + ".Server", in_signature="iisssiu", out_signature="iissssisqaayu")
    def ResolveService(self, iface, proto, name, type_, domain, aproto, flags):
        port, *txt = os.environ["FAKE_AVAHI_RESOLVE"].split(" ")
        note("resolve " + name)
        return (1, 0, name, type_, domain, "fake.local", 0, "127.0.0.1", int(port),
                [dbus.ByteArray(t.encode()) for t in txt], 0)

    @dbus.service.signal(AVAHI + ".Server", signature="is")
    def StateChanged(self, state, error):
        pass

    def set_state(self, state):
        self.state = state
        self.StateChanged(state, "")
        return False


dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
server = Server(bus)
name = dbus.service.BusName(AVAHI, bus)
if server.state != 2:
    GLib.timeout_add(1000, server.set_state, 2)


def host_name_change():
    server.set_state(1)
    GLib.timeout_add(300, server.set_state, 2)
    return False


signal.signal(signal.SIGUSR1, lambda *_: GLib.idle_add(host_name_change))
signal.signal(signal.SIGTERM, lambda *_: loop.quit())
note("up")
loop = GLib.MainLoop()
loop.run()
