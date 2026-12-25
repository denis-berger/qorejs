#!/usr/bin/env python3
"""
A stand-in bluetoothd with one device to connect to, on the SESSION bus: the peer of
the central role (test-bluetooth-binding.sh). Qt Bluetooth needs
BLUETOOTH_FORCE_DBUS_LE_VERSION=5.80 to talk to it.

AA:BB:CC:DD:EE:FF, name "peer", has two services:
  fff0   fff1 read/write/notify, value 01     descriptors 2901 "A", 2902
         fff2 read/notify, value 02           descriptors 2901 "B", 2902
         2a4d read/write, value 1e            two characteristics of one UUID,
         2a4d read/write, value 1f            as a HID device has its reports
  fff8   fff9 read, value 09

/ctl x.Ctl.Adverts(n): n more devices are seen, each time with new addresses.
Prints "READY", then "write <uuid> <bytes>" and "notify <uuid>" as they come.
"""

import dbus
import dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib

PROPERTIES = "org.freedesktop.DBus.Properties"
MANAGER = "org.freedesktop.DBus.ObjectManager"
HCI = "/org/bluez/hci0"
DEVICE = HCI + "/dev_AA_BB_CC_DD_EE_FF"
OBJECTS = {}


def uuid(short):
    return "0000%s-0000-1000-8000-00805f9b34fb" % short


def octets(*values):
    return dbus.Array([dbus.Byte(v) for v in values], signature="y")


def strings(*values):
    return dbus.Array(values, signature="s")


def say(*args):
    print(*args, flush=True)


class Object(dbus.service.Object):
    def __init__(self, bus, path, interface, properties):
        super().__init__(bus, path)
        self.interface, self.properties = interface, properties
        OBJECTS[path] = self

    @dbus.service.method(PROPERTIES, in_signature="ss", out_signature="v")
    def Get(self, interface, name):
        return self.properties[name]

    @dbus.service.method(PROPERTIES, in_signature="s", out_signature="a{sv}")
    def GetAll(self, interface):
        return self.properties if interface == self.interface else {}

    @dbus.service.method(PROPERTIES, in_signature="ssv")
    def Set(self, interface, name, value):
        self.properties[name] = value

    @dbus.service.signal(PROPERTIES, signature="sa{sv}as")
    def PropertiesChanged(self, interface, changed, invalidated):
        pass

    def change(self, **changed):
        self.properties.update(changed)
        self.PropertiesChanged(self.interface, changed, strings())

    def short(self):
        return str(self.properties["UUID"])[4:8]


class Root(dbus.service.Object):
    @dbus.service.method(MANAGER, out_signature="a{oa{sa{sv}}}")
    def GetManagedObjects(self):
        return {p: {o.interface: o.properties} for p, o in OBJECTS.items()}

    @dbus.service.signal(MANAGER, signature="oa{sa{sv}}")
    def InterfacesAdded(self, path, interfaces):
        pass


class Adapter(Object):
    @dbus.service.method("org.bluez.Adapter1", in_signature="a{sv}")
    def SetDiscoveryFilter(self, options):
        pass

    @dbus.service.method("org.bluez.Adapter1")
    def StartDiscovery(self):
        self.change(Discovering=True)

    @dbus.service.method("org.bluez.Adapter1")
    def StopDiscovery(self):
        self.change(Discovering=False)


class Device(Object):
    @dbus.service.method("org.bluez.Device1")
    def Connect(self):
        GLib.timeout_add(20, lambda: self.change(Connected=True))
        GLib.timeout_add(60, lambda: self.change(ServicesResolved=True))

    @dbus.service.method("org.bluez.Device1")
    def Disconnect(self):
        self.change(ServicesResolved=False)
        self.change(Connected=False)


class Attribute(Object):
    def write(self, value):
        say("write", self.short(), " ".join("%02x" % b for b in value))
        self.properties["Value"] = value


class Characteristic(Attribute):
    @dbus.service.method("org.bluez.GattCharacteristic1", in_signature="a{sv}", out_signature="ay")
    def ReadValue(self, options):
        return self.properties["Value"]

    @dbus.service.method("org.bluez.GattCharacteristic1", in_signature="aya{sv}")
    def WriteValue(self, value, options):
        self.write(value)

    @dbus.service.method("org.bluez.GattCharacteristic1")
    def StartNotify(self):
        say("notify", self.short())
        self.change(Notifying=True)

    @dbus.service.method("org.bluez.GattCharacteristic1")
    def StopNotify(self):
        self.change(Notifying=False)


class Descriptor(Attribute):
    @dbus.service.method("org.bluez.GattDescriptor1", in_signature="a{sv}", out_signature="ay")
    def ReadValue(self, options):
        return self.properties["Value"]

    @dbus.service.method("org.bluez.GattDescriptor1", in_signature="aya{sv}")
    def WriteValue(self, value, options):
        self.write(value)


class Control(dbus.service.Object):
    root, seen = None, 0

    @dbus.service.method("x.Ctl", in_signature="i")
    def Adverts(self, count):
        for _ in range(count):
            Control.seen += 1
            n = Control.seen
            address = "%02X:%02X:%02X:00:00:01" % (0xC0 | n >> 16, n >> 8 & 255, n & 255)
            self.root.InterfacesAdded(HCI + "/dev_" + address.replace(":", "_"), {
                "org.bluez.Device1": {
                    "Address": address, "AddressType": "random", "Name": "x%d" % n,
                    "Alias": "x%d" % n, "Adapter": dbus.ObjectPath(HCI), "Connected": False,
                    "RSSI": dbus.Int16(-50), "UUIDs": strings(), "Paired": False}})


def main():
    DBusGMainLoop(set_as_default=True)
    bus = dbus.SessionBus()
    name = dbus.service.BusName("org.bluez", bus, do_not_queue=True)
    path = dbus.ObjectPath

    Control(bus, "/ctl").root = Root(bus, "/")
    Object(bus, "/org/bluez", "org.bluez.AgentManager1", {})
    Adapter(bus, HCI, "org.bluez.Adapter1", {
        "Address": "00:11:22:33:44:55", "Name": "fake", "Alias": "fake", "Powered": True,
        "Discovering": False, "Discoverable": False, "Pairable": False,
        "Class": dbus.UInt32(0), "UUIDs": strings()})
    Device(bus, DEVICE, "org.bluez.Device1", {
        "Address": "AA:BB:CC:DD:EE:FF", "AddressType": "public", "Name": "peer",
        "Alias": "peer", "Adapter": path(HCI), "Connected": False, "ServicesResolved": False,
        "Paired": False, "Trusted": False, "Blocked": False, "LegacyPairing": False,
        "RSSI": dbus.Int16(-40), "UUIDs": strings(uuid("fff0"), uuid("fff8"))})

    def service(index, short):
        p = DEVICE + "/service%d" % index
        Object(bus, p, "org.bluez.GattService1", {
            "UUID": uuid(short), "Device": path(DEVICE), "Primary": True,
            "Includes": dbus.Array([], signature="o")})
        return p

    def characteristic(parent, index, short, flags, value, label=None):
        p = parent + "/char%d" % index
        Characteristic(bus, p, "org.bluez.GattCharacteristic1", {
            "UUID": uuid(short), "Service": path(parent), "Value": octets(value),
            "Notifying": False, "Flags": strings(*flags)})
        for i, (d, v) in enumerate([("2901", [ord(label)]), ("2902", [0, 0])] if label else []):
            Descriptor(bus, p + "/desc%d" % i, "org.bluez.GattDescriptor1", {
                "UUID": uuid(d), "Characteristic": path(p), "Value": octets(*v),
                "Flags": strings("read", "write")})

    first = service(0, "fff0")
    characteristic(first, 0, "fff1", ["read", "write", "notify"], 1, "A")
    characteristic(first, 1, "fff2", ["read", "notify"], 2, "B")
    characteristic(first, 2, "2a4d", ["read", "write"], 30)
    characteristic(first, 3, "2a4d", ["read", "write"], 31)
    characteristic(service(1, "fff8"), 0, "fff9", ["read"], 9)

    say("READY")
    GLib.MainLoop().run()
    del name


main()
