#!/usr/bin/env python3
"""
A stand-in bluetoothd on the SESSION bus, for the BlueZ elements' lifecycle
tests (test-bluez-restart.js): owns org.bluez and answers the manager calls
LEAdvertisement / GattServer / PairingAgent make, without a radio.

  /org/bluez        org.bluez.AgentManager1       RegisterAgent, UnregisterAgent,
                                                  RequestDefaultAgent
  /org/bluez/hci0   org.bluez.LEAdvertisingManager1  Register/UnregisterAdvertisement
                    org.bluez.GattManager1           Register/UnregisterApplication

Usage: fake-bluez.py [--adapter-delay SECONDS]

--adapter-delay: own org.bluez at once but export /org/bluez/hci0 only after
that long — a real bluetoothd takes its name before its adapters exist, so
calls to the adapter fail (UnknownMethod/UnknownObject) for a moment.

Prints "READY" once it owns the name, then one line per call it served
("RegisterAdvertisement /path", ...). On SIGTERM it calls Release on every
advertisement and agent still registered — as bluetoothd does on its way
down — then exits.
"""

import signal
import sys

import dbus
import dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib


def say(*a):
    print(*a, flush=True)


REGISTERED = {}     # (sender, path) -> interface Release lives on


class Root(dbus.service.Object):
    @dbus.service.method("org.bluez.AgentManager1", in_signature="os", sender_keyword="sender")
    def RegisterAgent(self, path, cap, sender=None):
        REGISTERED[(sender, path)] = "org.bluez.Agent1"
        say("RegisterAgent", path)

    @dbus.service.method("org.bluez.AgentManager1", in_signature="o", sender_keyword="sender")
    def UnregisterAgent(self, path, sender=None):
        REGISTERED.pop((sender, path), None)
        say("UnregisterAgent", path)

    @dbus.service.method("org.bluez.AgentManager1", in_signature="o")
    def RequestDefaultAgent(self, path):
        say("RequestDefaultAgent", path)


class Adapter(dbus.service.Object):
    @dbus.service.method("org.bluez.LEAdvertisingManager1", in_signature="oa{sv}",
                         sender_keyword="sender")
    def RegisterAdvertisement(self, path, opts, sender=None):
        REGISTERED[(sender, path)] = "org.bluez.LEAdvertisement1"
        say("RegisterAdvertisement", path)

    @dbus.service.method("org.bluez.LEAdvertisingManager1", in_signature="o",
                         sender_keyword="sender")
    def UnregisterAdvertisement(self, path, sender=None):
        REGISTERED.pop((sender, path), None)
        say("UnregisterAdvertisement", path)

    @dbus.service.method("org.bluez.GattManager1", in_signature="oa{sv}")
    def RegisterApplication(self, path, opts):
        say("RegisterApplication", path)

    @dbus.service.method("org.bluez.GattManager1", in_signature="o")
    def UnregisterApplication(self, path):
        say("UnregisterApplication", path)


def main():
    delay = 0.0
    if len(sys.argv) == 3 and sys.argv[1] == "--adapter-delay":
        delay = float(sys.argv[2])
    DBusGMainLoop(set_as_default=True)
    bus = dbus.SessionBus()
    name = dbus.service.BusName("org.bluez", bus, do_not_queue=True)
    Root(bus, "/org/bluez")
    adapter = []

    def export_adapter():
        adapter.append(Adapter(bus, "/org/bluez/hci0"))
        say("ADAPTER")
        return False

    if delay > 0:
        GLib.timeout_add(int(delay * 1000), export_adapter)
    else:
        export_adapter()
    loop = GLib.MainLoop()
    def shutdown(*_):
        for (sender, path), iface in list(REGISTERED.items()):
            try:
                bus.get_object(sender, path).Release(dbus_interface=iface, timeout=2)
                say("Released", path)
            except dbus.DBusException as e:
                say("Release failed", path, e.get_dbus_name())
        loop.quit()

    signal.signal(signal.SIGTERM, shutdown)
    say("READY")
    loop.run()
    del name


if __name__ == "__main__":
    main()
