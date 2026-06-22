#!/usr/bin/env qorejs
var { QDBusInterface } = require('qore:dbus');
// Query the D-Bus session bus for all registered well-known names.
// Also fetches the bus ID and the name owner of org.freedesktop.DBus.
//
// Usage: qorejs examples/dbus-query.js

var bus = new QDBusInterface(
    "org.freedesktop.DBus",
    "/org/freedesktop/DBus",
    "org.freedesktop.DBus",
    "session"
);

if (!bus.isValid()) {
    console.error("Failed to connect to session bus:", bus.lastError());
    exit(1);
}

var id = bus.call("GetId", []);
console.log("Session bus ID:", id ? id[0] : "(unknown)");

var names = bus.call("ListNames", []);
if (!names) {
    console.error("ListNames failed:", bus.lastError());
    exit(1);
}

console.log("Registered names:");
var list = names[0];
for (var i = 0; i < list.length; i++) {
    console.log(" ", list[i]);
}

exit(0);
