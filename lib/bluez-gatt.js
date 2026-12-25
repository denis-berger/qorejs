// lib/bluez-gatt.js — a BLE GATT server (peripheral) straight through BlueZ D-Bus
//
// Qt 6.8's peripheral role on BlueZ reports no connect, no subscribe and no
// per-read event, and advertises legacy-only. This module registers a GATT
// application with the adapter's GattManager1 instead: an ObjectManager root
// plus one exported object per service / characteristic / descriptor, over
// qore:dbus. Names ARE BlueZ's (org.bluez.GattService1 / GattCharacteristic1 /
// GattDescriptor1 properties and methods) — BlueZ's gatt-api doc is the
// manual. Advertise it with lib/bluez-advertisement.js (Type "peripheral").
// See plans/025-bluetooth.md (GATT peripheral).
//
//   var gatt = require("qorejs/bluez-gatt");   // in-tree: "../lib/bluez-gatt"
//   var app = new gatt.GattApplication();
//   var svc = app.addService({ UUID: "fff0" });
//   var ch = svc.addCharacteristic({
//       UUID: "fff1", Flags: ["read", "write", "notify"], Value: [0],
//       WriteValue: function (value, options) { ... },     // optional
//       StartNotify: function () { ... }                   // optional
//   });
//   app.onConnection = function (address, connected) { ... };
//   app.register().then(function () { ch.notify([1]); });
//
// Values (Value, notify(), handler returns) take an ArrayBuffer, a typed
// array, an array of byte values or a string (sent as UTF-8). UUIDs take the
// 16/32-bit short form or a full one.
//
// ReadValue / WriteValue handlers answer by returning — a value, or a
// Promise of one (the D-Bus reply is delayed until it settles; a rejection
// with gatt.error(...) sends that error, any other one org.bluez.Error.Failed).
// StartNotify / StopNotify are synchronous. ReadValue(options) returns the WHOLE
// value; the module applies options.offset (long reads). Without a
// ReadValue the stored Value is served; without a WriteValue a write
// replaces it (offset writes splice). Throw, or return gatt.error("Name"),
// to answer with org.bluez.Error.<Name> (e.g. "NotPermitted").

var dbus = require("qore:dbus");

var nextApp = 0;

function fullUuid(s) {
    s = String(s).toLowerCase().replace(/[{}]/g, "").replace(/^0x/, "");
    if (/^[0-9a-f]{4}$/.test(s)) s = "0000" + s;
    if (/^[0-9a-f]{8}$/.test(s)) s += "-0000-1000-8000-00805f9b34fb";
    if (!/^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/.test(s))
        throw new TypeError("bluez-gatt: '" + s + "' is not a UUID");
    return s;
}

function utf8(s) {
    var out = [];
    for (var i = 0; i < s.length; i++) {
        var c = s.charCodeAt(i);
        if (c >= 0xd800 && c < 0xdc00 && i + 1 < s.length) {
            c = 0x10000 + ((c - 0xd800) << 10) + (s.charCodeAt(++i) - 0xdc00);
        }
        if (c < 0x80) out.push(c);
        else if (c < 0x800) out.push(0xc0 | c >> 6, 0x80 | c & 63);
        else if (c < 0x10000) out.push(0xe0 | c >> 12, 0x80 | c >> 6 & 63, 0x80 | c & 63);
        else out.push(0xf0 | c >> 18, 0x80 | c >> 12 & 63, 0x80 | c >> 6 & 63, 0x80 | c & 63);
    }
    return out;
}

function toBuffer(v, what) {
    if (v instanceof ArrayBuffer) return v;
    if (ArrayBuffer.isView(v)) return v.buffer.slice(v.byteOffset, v.byteOffset + v.byteLength);
    if (Array.isArray(v)) return new Uint8Array(v).buffer;
    if (typeof v === "string") return new Uint8Array(utf8(v)).buffer;
    throw new TypeError(what + ": expected an ArrayBuffer, a typed array, an array of " +
                        "byte values or a string");
}

function error(name, message) {
    return { __dbusError: "org.bluez.Error." + name, message: message || name };
}

function isError(r) { return r !== null && typeof r === "object" && r.__dbusError; }

// Answer an `async: true` D-Bus call: run() is the handler, finish(value)
// turns its result into the reply value. A throw or rejection carrying
// gatt.error(...) answers that error, any other one org.bluez.Error.Failed.
// Caught explicitly on every path: a thrown non-Error would otherwise reach
// the export as a plain return (ignored for async: no reply at all), and
// throws inside .then are swallowed (quirk #17).
function settle(run, reply, finish) {
    function fail(e) {
        if (isError(e)) reply.resolve(e);
        else reply.reject("org.bluez.Error.Failed", String(e && e.message || e));
    }
    function done(v) {
        try { reply.resolve(finish(v)); } catch (e) { fail(e); }
    }
    var r;
    try { r = run(); } catch (e) { fail(e); return; }
    if (r && typeof r.then === "function") r.then(done, fail);
    else done(r);
}

function check(spec, allowed, what) {
    Object.keys(spec).forEach(function (k) {
        if (allowed.indexOf(k) < 0)
            throw new TypeError("bluez-gatt: unknown " + what + " option '" + k +
                                "' (allowed: " + allowed.join(", ") + ")");
    });
    if (spec.UUID === undefined) throw new TypeError("bluez-gatt: " + what + " needs a UUID");
}

// One readable/writable attribute (characteristic or descriptor): the shared
// Value store and the ReadValue / WriteValue D-Bus methods.
function Attribute(spec, what) {
    this.uuid = fullUuid(spec.UUID);
    this.flags = (spec.Flags || ["read"]).slice();
    this._value = toBuffer(spec.Value !== undefined ? spec.Value : [], what + " Value");
    this._read = spec.ReadValue || null;
    this._write = spec.WriteValue || null;
}

Attribute.prototype.value = function () { return this._value; };

Attribute.prototype._methods = function () {
    var self = this;
    return {
        ReadValue: { in: "a{sv}", out: "ay", async: true, call: function (options, reply) {
            settle(function () { return self._read ? self._read(options) : self._value; },
                   reply, function (whole) {
                if (isError(whole)) return whole;
                var buf = toBuffer(whole, "ReadValue result");
                var off = options.offset || 0;
                if (off > buf.byteLength) return error("InvalidOffset");
                return buf.slice(off);
            });
        } },
        WriteValue: { in: "aya{sv}", async: true, call: function (value, options, reply) {
            if (self._write) {
                settle(function () { return self._write(value, options); }, reply, function (r) {
                    return isError(r) ? r : undefined;
                });
                return;
            }
            reply.resolve(self._store(value, options));
        } }
    };
};

// The default write: replace the value, or splice at options.offset.
Attribute.prototype._store = function (value, options) {
    var off = options.offset || 0;
    if (off === 0) {
        this._value = value;
        return undefined;
    }
    var cur = new Uint8Array(this._value), add = new Uint8Array(value);
    if (off > cur.length) return error("InvalidOffset");
    var next = new Uint8Array(Math.max(cur.length, off + add.length));
    next.set(cur);
    next.set(add, off);
    this._value = next.buffer;
    return undefined;
};

// --- descriptor -------------------------------------------------------------

function Descriptor(chr, index, spec) {
    check(spec, ["UUID", "Flags", "Value", "ReadValue", "WriteValue"], "descriptor");
    Attribute.call(this, spec, "descriptor");
    this.characteristic = chr;
    this.path = chr.path + "/desc" + index;
}
Descriptor.prototype = Object.create(Attribute.prototype);

Descriptor.prototype._export = function (bus) {
    var self = this;
    this._obj = bus.exportObject(this.path, {
        interface: "org.bluez.GattDescriptor1",
        properties: {
            UUID: { type: "s", value: this.uuid },
            Characteristic: { type: "o", value: this.characteristic.path },
            Flags: { type: "as", value: this.flags },
            Value: { type: "ay", get: function () { return self._value; } }
        },
        methods: this._methods()
    });
};

// --- characteristic ----------------------------------------------------------

function Characteristic(svc, index, spec) {
    check(spec, ["UUID", "Flags", "Value", "ReadValue", "WriteValue",
                 "StartNotify", "StopNotify"], "characteristic");
    Attribute.call(this, spec, "characteristic");
    this.service = svc;
    this.path = svc.path + "/char" + index;
    this.notifying = false;
    this.descriptors = [];
    this._start = spec.StartNotify || null;
    this._stop = spec.StopNotify || null;
}
Characteristic.prototype = Object.create(Attribute.prototype);

// BlueZ adds the CCCD (0x2902) itself for notify/indicate — don't declare it.
Characteristic.prototype.addDescriptor = function (spec) {
    if (this.service.application._registered)
        throw new TypeError("bluez-gatt: add descriptors before register()");
    var d = new Descriptor(this, this.descriptors.length, spec);
    this.descriptors.push(d);
    return d;
};

// Store the value and, while a central is subscribed, push it as a
// notification/indication (BlueZ turns PropertiesChanged(Value) into ATT).
// Returns whether it was pushed.
Characteristic.prototype.notify = function (value) {
    this._value = toBuffer(value, "notify value");
    if (!this.notifying || !this._obj) return false;
    this._obj.propertiesChanged(["Value"]);
    return true;
};

Characteristic.prototype._export = function (bus) {
    var self = this;
    var methods = this._methods();
    methods.StartNotify = { call: function () {
        if (self.notifying) return undefined;
        self.notifying = true;
        self._obj.propertiesChanged(["Notifying"]);
        if (self._start) self._start();
        return undefined;
    } };
    methods.StopNotify = { call: function () {
        if (!self.notifying) return undefined;
        self.notifying = false;
        self._obj.propertiesChanged(["Notifying"]);
        if (self._stop) self._stop();
        return undefined;
    } };
    this._obj = bus.exportObject(this.path, {
        interface: "org.bluez.GattCharacteristic1",
        properties: {
            UUID: { type: "s", value: this.uuid },
            Service: { type: "o", value: this.service.path },
            Flags: { type: "as", value: this.flags },
            Value: { type: "ay", get: function () { return self._value; } },
            Notifying: { type: "b", get: function () { return self.notifying; } }
        },
        methods: methods
    });
    this.descriptors.forEach(function (d) { d._export(bus); });
};

// --- service -----------------------------------------------------------------

function Service(app, index, spec) {
    check(spec, ["UUID", "Primary"], "service");
    this.application = app;
    this.uuid = fullUuid(spec.UUID);
    this.primary = spec.Primary !== false;
    this.path = app.path + "/service" + index;
    this.characteristics = [];
}

Service.prototype.addCharacteristic = function (spec) {
    if (this.application._registered)
        throw new TypeError("bluez-gatt: add characteristics before register()");
    var c = new Characteristic(this, this.characteristics.length, spec);
    this.characteristics.push(c);
    return c;
};

Service.prototype._export = function (bus) {
    this._obj = bus.exportObject(this.path, {
        interface: "org.bluez.GattService1",
        properties: {
            UUID: { type: "s", value: this.uuid },
            Primary: { type: "b", value: this.primary }
        }
    });
    this.characteristics.forEach(function (c) { c._export(bus); });
};

// --- application ---------------------------------------------------------------

// new GattApplication({ adapter: "hci0" }) — `bus: "session"` only for tests
// (an out-of-process caller on the system bus is refused by BlueZ's policy).
function GattApplication(opts) {
    opts = opts || {};
    this.adapter = opts.adapter || "hci0";
    this.path = "/io/qorejs/gatt" + (nextApp++);
    this.services = [];
    this.onConnection = null;   // function (address, connected, devicePath)
    this._registered = false;
    this._bus = new dbus.DBusConnection(opts.bus || "system");
}

GattApplication.prototype.addService = function (spec) {
    if (this._registered) throw new TypeError("bluez-gatt: add services before register()");
    var s = new Service(this, this.services.length, spec);
    this.services.push(s);
    return s;
};

GattApplication.prototype._objects = function () {
    var all = [this._root];
    this.services.forEach(function (s) {
        all.push(s._obj);
        s.characteristics.forEach(function (c) {
            all.push(c._obj);
            c.descriptors.forEach(function (d) { all.push(d._obj); });
        });
    });
    return all;
};

// Promise: resolves once BlueZ accepted the application (it reads the whole
// tree through GetManagedObjects while this call is pending).
// Export the object tree (ObjectManager root + services/characteristics/
// descriptors) without telling BlueZ — register() does both; tests call it
// alone to drive the objects over D-Bus the way BlueZ would.
GattApplication.prototype._exportTree = function () {
    var self = this;
    if (this._root) return;
    this._root = this._bus.exportObject(this.path, { objectManager: true });
    this.services.forEach(function (s) { s._export(self._bus); });
};

GattApplication.prototype.register = function () {
    var self = this;
    if (this._registered) return Promise.resolve(this);
    this._exportTree();
    this._watchConnections();
    this._mgr = new dbus.QDBusInterface("org.bluez", "/org/bluez/" + this.adapter,
                                        "org.bluez.GattManager1", "system");
    return new Promise(function (resolve, reject) {
        self._mgr.callAsync("RegisterApplication", [self.path, {}], function (reply, err) {
            if (err) {
                self._teardown();
                reject(new Error("RegisterApplication: " + err));
                return;
            }
            self._registered = true;
            resolve(self);
        }, "oa{sv}");
    });
};

// Device1.Connected changes on this adapter. Any connection counts — also one
// this host opened as a central, or a classic (BR/EDR) link. A central with a
// fresh random (private) address — every phone — has no device object yet:
// BlueZ creates it already connected, so the connect arrives as
// InterfacesAdded, not PropertiesChanged.
GattApplication.prototype._watchConnections = function () {
    var self = this;
    var prefix = "/org/bluez/" + this.adapter + "/dev_";
    function report(path, connected) {
        if (!self.onConnection || connected === undefined) return;
        if (path.indexOf(prefix) !== 0 || path.indexOf("/", prefix.length) !== -1) return;
        self.onConnection(path.slice(prefix.length).replace(/_/g, ":"), connected, path);
    }
    this._subs = [
        this._bus.subscribe("org.bluez", "", "org.freedesktop.DBus.Properties",
                            "PropertiesChanged", function (args, path) {
            if (args[0] === "org.bluez.Device1") report(path, args[1].Connected);
        }),
        this._bus.subscribe("org.bluez", "/", "org.freedesktop.DBus.ObjectManager",
                            "InterfacesAdded", function (args) {
            var dev = args[1]["org.bluez.Device1"];
            if (dev && dev.Connected) report(args[0], true);
        })
    ];
};

GattApplication.prototype._teardown = function () {
    if (this._subs) {
        this._subs.forEach(function (s) { s.unsubscribe(); });
        this._subs = null;
    }
    if (this._root) this._objects().forEach(function (o) { if (o) o.unregister(); });
    this._root = null;
    this._registered = false;
};

// Promise: resolves when BlueZ dropped the application and every export is
// gone (the exports are what keep the process alive while serving).
GattApplication.prototype.unregister = function () {
    var self = this;
    if (!this._registered) {
        if (this._root) this._teardown();
        return Promise.resolve();
    }
    return new Promise(function (resolve, reject) {
        self._mgr.callAsync("UnregisterApplication", [self.path], function (reply, err) {
            self._teardown();
            if (err) reject(new Error("UnregisterApplication: " + err));
            else resolve();
        }, "o");
    });
};

module.exports = { GattApplication: GattApplication, error: error, fullUuid: fullUuid };
