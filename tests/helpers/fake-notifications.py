"""A desktop's notification service on a private bus, for test-examples-peers.sh: runs the
command it is given and prints what arrived, with the types of the hints."""
import subprocess
import sys
import threading

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
name = dbus.service.BusName("org.freedesktop.Notifications", bus)
loop = GLib.MainLoop()


class Service(dbus.service.Object):
    @dbus.service.method("org.freedesktop.Notifications", in_signature="susssasa{sv}i", out_signature="u")
    def Notify(self, app, replaces, icon, title, text, actions, hints, timeout):
        image = hints["image-data"]
        print(title, text, type(hints["urgency"]).__name__, int(hints["urgency"]),
              type(image).__name__, len(image[6]) == image[1] * image[2], flush=True)
        return 7


def client():
    code = subprocess.run(sys.argv[1:]).returncode
    GLib.idle_add(lambda: (codes.append(code), loop.quit())[0])


codes = []
service = Service(bus, "/org/freedesktop/Notifications")
threading.Thread(target=client).start()
loop.run()
sys.exit(codes[0])
