#!/usr/bin/env qorejs
var { QDBusInterface, QDBusVariant } = require("qore:dbus");
// A desktop notification with a colored icon. The hints are variants, and the notification
// service looks at the type inside: the urgency has to be a byte, the picture a struct.
// QDBusVariant names that type; a plain 2 would go out as an int.
//
// Usage: qorejs examples/dbus-notify.js [title] [text] [low|normal|critical]

var LEVELS = { low: [0x50, 0xa0, 0x50], normal: [0x40, 0x80, 0xd0], critical: [0xd0, 0x30, 0x30] };
var title = argv[1] || "Hello from qorejs", text = argv[2] || "", level = argv[3] || "normal";

// `size` x `size` pixels of one color, RGB.
function icon(color, size) {
    var pixels = new Uint8Array(size * size * 3);
    for (var i = 0; i < pixels.length; i++) pixels[i] = color[i % 3];
    // width, height, bytes per row, alpha, bits per sample, channels, data
    return new QDBusVariant([size, size, size * 3, false, 8, 3, pixels], "(iiibiiay)");
}

function notify() {
    var urgency = Object.keys(LEVELS).indexOf(level);
    if (urgency < 0) return "no such level: " + level;
    var service = new QDBusInterface("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                                     "org.freedesktop.Notifications");
    var reply = service.call("Notify", ["qorejs", 0, "", title, text, [], {
        urgency: new QDBusVariant(urgency, "y"),
        "image-data": icon(LEVELS[level], 32)
    }, -1], "susssasa{sv}i");
    if (!reply) return service.lastError();
    console.log("notification", reply[0]);
    return "";
}

var error = notify();
if (error) console.error(error);
exit(error ? 1 : 0);
