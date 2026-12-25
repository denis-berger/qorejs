#!/usr/bin/env python3
"""
A stand-in bluetoothd on the SESSION bus, for the lifecycle tests of the BlueZ
elements (test-bluez-restart.js) and of lib/bluez-*.js (test-bluez-scripts.sh):
owns org.bluez and answers the manager calls they make, without a radio.

  /org/bluez        org.bluez.AgentManager1       RegisterAgent, UnregisterAgent,
                                                  RequestDefaultAgent
  /org/bluez/hci0   org.bluez.LEAdvertisingManager1  Register/UnregisterAdvertisement
                    org.bluez.GattManager1           Register/UnregisterApplication
  /org/bluez        io.qorejs.FakeBluez           Registered -> the paths registered now,
                                                  Connect: a device's Connected signal

A second registration of a path answers AlreadyExists, taking back one that is not
there DoesNotExist, both as bluetoothd does.

Usage: fake-bluez.py [--adapter-delay SECONDS] [--answer-delay SECONDS] [--refuse]

--adapter-delay: own org.bluez at once but export /org/bluez/hci0 only after
that long — a real bluetoothd takes its name before its adapters exist, so
calls to the adapter fail (UnknownMethod/UnknownObject) for a moment.
--answer-delay: a Register... call is answered only after that long.
--refuse: every Register... call fails with org.bluez.Error.Failed.

Prints "READY" once it owns the name, then one line per call it served
("RegisterAdvertisement /path", ...). On SIGTERM it calls Release on every
advertisement and agent still registered — as bluetoothd does on its way
down — then exits.
"""

import argparse
import signal

import dbus
import dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib


def say(*a):
    print(*a, flush=True)


OPTIONS = None
REGISTERED = {}     # (sender, path) -> interface Release lives on, None without one


class BluezError(dbus.DBusException):
    def __init__(self, name, message):
        super().__init__(message, name="org.bluez.Error." + name)


def register(what, sender, path, interface, ok, err):
    if (sender, path) in REGISTERED:
        err(BluezError("AlreadyExists", "Already Exists"))
        return

    def answer():
        if OPTIONS.refuse:
            del REGISTERED[(sender, path)]
            err(BluezError("Failed", "Failed to register"))
        else:
            say(what, path)
            ok()
        return False

    REGISTERED[(sender, path)] = interface
    if OPTIONS.answer_delay > 0:
        GLib.timeout_add(int(OPTIONS.answer_delay * 1000), answer)
    else:
        answer()


def unregister(what, sender, path):
    if (sender, path) not in REGISTERED:
        raise BluezError("DoesNotExist", "Does Not Exist")
    del REGISTERED[(sender, path)]
    say(what, path)


CALL = dict(sender_keyword="sender")
ASYNC = dict(sender_keyword="sender", async_callbacks=("ok", "err"))


class Root(dbus.service.Object):
    device = None

    @dbus.service.method("org.bluez.AgentManager1", in_signature="os", **ASYNC)
    def RegisterAgent(self, path, cap, ok, err, sender=None):
        register("RegisterAgent", sender, path, "org.bluez.Agent1", ok, err)

    @dbus.service.method("org.bluez.AgentManager1", in_signature="o", **CALL)
    def UnregisterAgent(self, path, sender=None):
        unregister("UnregisterAgent", sender, path)

    @dbus.service.method("org.bluez.AgentManager1", in_signature="o")
    def RequestDefaultAgent(self, path):
        say("RequestDefaultAgent", path)

    @dbus.service.method("io.qorejs.FakeBluez", out_signature="as")
    def Registered(self):
        return dbus.Array([path for _, path in REGISTERED], signature="s")

    @dbus.service.method("io.qorejs.FakeBluez")
    def Connect(self):
        self.device = self.device or Device(self.connection, "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF")
        self.device.PropertiesChanged("org.bluez.Device1", {"Connected": True}, [])


class Manager(dbus.service.Object):
    root = None

    @dbus.service.method("org.freedesktop.DBus.ObjectManager", out_signature="a{oa{sa{sv}}}")
    def GetManagedObjects(self):
        known = {"/org/bluez/hci0": {"org.bluez.Adapter1": {"Powered": True}}}
        if self.root.device:
            known[self.root.device.path] = {"org.bluez.Device1": {"Connected": True}}
        return known


class Device(dbus.service.Object):
    def __init__(self, connection, path):
        super().__init__(connection, path)
        self.path = path

    @dbus.service.signal("org.freedesktop.DBus.Properties", signature="sa{sv}as")
    def PropertiesChanged(self, interface, changed, invalidated):
        pass


class Adapter(dbus.service.Object):
    @dbus.service.method("org.bluez.LEAdvertisingManager1", in_signature="oa{sv}", **ASYNC)
    def RegisterAdvertisement(self, path, opts, ok, err, sender=None):
        register("RegisterAdvertisement", sender, path, "org.bluez.LEAdvertisement1", ok, err)

    @dbus.service.method("org.bluez.LEAdvertisingManager1", in_signature="o", **CALL)
    def UnregisterAdvertisement(self, path, sender=None):
        unregister("UnregisterAdvertisement", sender, path)

    @dbus.service.method("org.bluez.GattManager1", in_signature="oa{sv}", **ASYNC)
    def RegisterApplication(self, path, opts, ok, err, sender=None):
        register("RegisterApplication", sender, path, None, ok, err)

    @dbus.service.method("org.bluez.GattManager1", in_signature="o", **CALL)
    def UnregisterApplication(self, path, sender=None):
        unregister("UnregisterApplication", sender, path)


def main():
    global OPTIONS
    parser = argparse.ArgumentParser()
    parser.add_argument("--adapter-delay", type=float, default=0.0)
    parser.add_argument("--answer-delay", type=float, default=0.0)
    parser.add_argument("--refuse", action="store_true")
    OPTIONS = parser.parse_args()
    delay = OPTIONS.adapter_delay

    DBusGMainLoop(set_as_default=True)
    bus = dbus.SessionBus()
    name = dbus.service.BusName("org.bluez", bus, do_not_queue=True)
    Manager.root = Root(bus, "/org/bluez")
    Manager(bus, "/")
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
            if iface is None:
                continue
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
