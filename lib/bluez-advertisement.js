// lib/bluez-advertisement.js — BLE advertising straight through BlueZ D-Bus
//
// Qt Bluetooth's advertiser has no PHY, no service data and no raw AD data,
// so beacons (legacy, extended, LE Coded long range) come from here instead:
// the script exports an org.bluez.LEAdvertisement1 object over qore:dbus and
// registers it with the adapter's LEAdvertisingManager1. The option names ARE
// BlueZ's property names — BlueZ's advertising API doc is the manual
// (org.bluez.LEAdvertisement.rst / advertising-api.txt). See
// plans/025-bluetooth.md (beacons).
//
//   var LEAdvertisement = require("qorejs/bluez-advertisement").LEAdvertisement;
//   (installed name; in-tree scripts use require("../lib/bluez-advertisement"))
//   var adv = new LEAdvertisement({
//       Type: "broadcast",                  // non-connectable beacon
//       SecondaryChannel: "Coded",          // LE Coded on both primary + secondary
//       ManufacturerData: { 0xffff: [0x01, 0x02] },
//       MinInterval: 100, MaxInterval: 100  // ms
//   });
//   adv.register().then(function () { ... });
//   adv.update({ ManufacturerData: { 0xffff: [0x01, 0x03] } });   // live payload
//   adv.unregister();
//
// Byte values (ManufacturerData / ServiceData / Data) take an ArrayBuffer, a
// typed array or an array of numbers. The property SET is fixed at
// construction (D-Bus has no "absent" value); update() changes values only.
//
// An object is good for one registration: after a refused register(), an
// unregister() or a Release from BlueZ its export is gone. The export is what
// keeps the process alive, so an object that is never registered needs an
// unregister() too.
//
// Rule learned on hardware (2026-10-19): an EXTENDED (SecondaryChannel set)
// advertisement with a LocalName / "local-name" include becomes SCANNABLE —
// BlueZ moves the name to a scan response and leaves the advertising data
// empty, which phones do not request on LE Coded; and a scannable extended
// advertisement may not also carry advertising data (kernel: Invalid
// Parameters). Such a combination is refused here: carry the payload in
// ManufacturerData / ServiceData.
//
// Rule learned on hardware (2026-10-20): every update() makes BlueZ re-add
// the whole advertising set (mgmt Add Ext Adv Params + Data), and a
// NON-connectable ("broadcast") set gets a fresh non-resolvable random
// address each time — a phone then sees a new device per update, each frozen
// at the payload it was first seen with. A changing beacon payload needs
// Type "peripheral" (connectable: the adapter's public address, stable across
// updates; with privacy on, an RPA that rotates on its own timer). Static
// "broadcast" beacons are unaffected.
//
// Known race (BlueZ 5.82): register() right after another advertisement's
// update() + unregister() can fail with "Failed to register advertisement"
// (kernel "Failed (0x03)") while BlueZ's refresh is still in flight — leave
// ~300 ms between them. Not retried here: a retry would also mask genuine
// parameter refusals, which BlueZ reports with the same error.

var dbus = require("qore:dbus");
var common = require("./bluez-common");

// BlueZ LEAdvertisement1 property -> D-Bus type.
var TYPES = {
    Type: "s",
    ServiceUUIDs: "as",
    ManufacturerData: "a{qv}",
    SolicitUUIDs: "as",
    ServiceData: "a{sv}",
    Data: "a{yv}",
    Discoverable: "b",
    DiscoverableTimeout: "q",
    Includes: "as",
    LocalName: "s",
    Appearance: "q",
    Duration: "q",
    Timeout: "q",
    SecondaryChannel: "s",
    MinInterval: "u",
    MaxInterval: "u",
    TxPower: "n"
};
var BYTE_DICTS = { ManufacturerData: 1, ServiceData: 1, Data: 1 };

var nextId = 0;

// Byte-valued dicts go to the wire as ArrayBuffers (qore:dbus sends an
// ArrayBuffer inside a variant as 'ay').
function normalize(name, value) {
    if (!BYTE_DICTS[name]) return value;
    if (value === null || typeof value !== "object" || Array.isArray(value))
        throw new TypeError(name + ": expected an object { key: bytes }");
    var out = {};
    Object.keys(value).forEach(function (k) {
        out[k] = common.toBuffer(value[k], name + "[" + k + "]");
    });
    return out;
}

function check(props) {
    Object.keys(props).forEach(function (k) {
        if (!TYPES.hasOwnProperty(k))
            throw new TypeError("LEAdvertisement: unknown property '" + k + "' (BlueZ " +
                                "LEAdvertisement1 names: " + Object.keys(TYPES).join(", ") + ")");
    });
    if (props.Type !== "broadcast" && props.Type !== "peripheral")
        throw new TypeError("LEAdvertisement: Type must be \"broadcast\" or \"peripheral\"");
    var named = props.LocalName !== undefined ||
                (props.Includes || []).indexOf("local-name") >= 0;
    if (props.SecondaryChannel !== undefined && named)
        throw new TypeError("LEAdvertisement: an extended advertisement (SecondaryChannel) " +
                            "with LocalName / \"local-name\" becomes scannable — BlueZ moves " +
                            "the name to a scan response that LE Coded scanners never " +
                            "request. Carry the payload in ManufacturerData / ServiceData.");
}

// new LEAdvertisement(props, { adapter: "hci0", onRelease: fn })
function LEAdvertisement(props, opts) {
    opts = opts || {};
    check(props);
    var self = this;
    this.adapter = opts.adapter || "hci0";
    this.path = "/io/qorejs/advertisement" + (nextId++);
    this.registered = false;
    this.onRelease = opts.onRelease || null;
    this._queue = new common.Queue();

    var values = {};
    var exported = {};
    Object.keys(props).forEach(function (k) {
        values[k] = normalize(k, props[k]);
        exported[k] = { type: TYPES[k], get: function () { return values[k]; } };
    });
    // BlueZ writes back the power the controller actually chose.
    if (exported.TxPower)
        exported.TxPower.set = function (v) { values.TxPower = v; };
    this._values = values;

    this._bus = new dbus.DBusConnection("system");
    this._obj = this._bus.exportObject(this.path, {
        interface: "org.bluez.LEAdvertisement1",
        properties: exported,
        methods: {
            // BlueZ dropped the advertisement (adapter off, bluetoothd gone).
            Release: { call: function () {
                self.registered = false;
                self._obj.unregister();
                if (self.onRelease) self.onRelease();
            } }
        }
    });
}

LEAdvertisement.prototype._call = function (method, args, sig) {
    return common.managerCall("/org/bluez/" + this.adapter, "org.bluez.LEAdvertisingManager1",
                              method, args, sig);
};

// Promise: resolves once BlueZ accepted the advertisement; rejects with the
// BlueZ error (`dbusError`: e.g. "org.bluez.Error.Failed" for parameters the
// controller refused — `btmon` shows which).
LEAdvertisement.prototype.register = function () {
    var self = this;
    return this._queue.run(function () {
        if (self.registered) return self;
        if (!self._obj.isRegistered()) throw new Error("LEAdvertisement: already released");
        return self._call("RegisterAdvertisement", [self.path, {}], "oa{sv}").then(function () {
            self.registered = true;
            return self;
        }, function (e) {
            self._obj.unregister();
            throw e;
        });
    });
};

// The TX power in effect: what BlueZ wrote back, else what was requested.
LEAdvertisement.prototype.txPower = function () { return this._values.TxPower; };

// Change property values in place; BlueZ re-reads them on PropertiesChanged
// and refreshes the advertisement without a new RegisterAdvertisement — but
// re-adds the set in the kernel, so "broadcast" gets a new address (above).
LEAdvertisement.prototype.update = function (changes) {
    var self = this;
    var names = Object.keys(changes);
    names.forEach(function (k) {
        if (!self._values.hasOwnProperty(k))
            throw new TypeError("LEAdvertisement.update: '" + k + "' was not set at " +
                                "construction (the property set is fixed)");
    });
    var next = Object.assign({}, this._values);
    names.forEach(function (k) { next[k] = changes[k]; });
    check(next);
    names.forEach(function (k) { next[k] = normalize(k, changes[k]); });
    // The exported getters read _values, also for the signal; a value that does
    // not fit its type throws there, and then nothing has changed.
    var before = Object.assign({}, this._values);
    Object.assign(this._values, next);
    try {
        this._obj.propertiesChanged(names);
    } catch (e) {
        Object.assign(this._values, before);
        throw e;
    }
};

// Promise: resolves when BlueZ dropped it and the export is gone (also when
// it was never registered). The exported object is what keeps the process
// alive while advertising.
LEAdvertisement.prototype.unregister = function () {
    var self = this;
    return this._queue.run(function () {
        if (!self.registered) {
            self._obj.unregister();
            return undefined;
        }
        function gone() { self.registered = false; self._obj.unregister(); }
        return self._call("UnregisterAdvertisement", [self.path], "o").then(gone, function (e) {
            gone();
            throw e;
        });
    });
};

module.exports = { LEAdvertisement: LEAdvertisement, TYPES: TYPES };
