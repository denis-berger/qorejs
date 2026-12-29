// lib/bluez-advertisement.js — BLE advertising through BlueZ's D-Bus interface: Qt's advertiser
// has no PHY, no service data and no raw data. How to use it, and what was learned on hardware:
// docs/qorejs/06-qore-namespace.md, "Beacons". The names of the options are BlueZ's
// (org.bluez.LEAdvertisement1).
//
//   var LEAdvertisement = require("qorejs/bluez-advertisement").LEAdvertisement;
//   var adv = new LEAdvertisement({ Type: "peripheral", ManufacturerData: { 0xffff: [1, 2] } });
//   adv.register().then(function () { adv.update({ ManufacturerData: { 0xffff: [1, 3] } }); });
//   adv.unregister();
//
// The export keeps the process alive, so an object that is never registered needs an
// unregister() too.
//
// An extended advertisement (SecondaryChannel) with a name is refused here: BlueZ puts the name
// into a scan response and leaves the advertising data empty, which a phone never sees on LE
// Coded.
//
// BlueZ 5.82 may refuse a register() within about 300 ms of the update() and unregister() of
// another advertisement. It is not tried again here: BlueZ says the same of parameters that
// really are wrong.

var dbus = require("qore:dbus");
var common = require("./bluez-common");

// The properties of LEAdvertisement1 and their D-Bus types.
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

// qore:dbus sends an ArrayBuffer inside a variant as 'ay'.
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

// opts: { adapter: "hci0", onRelease: fn }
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
    // BlueZ writes back the power that the controller has chosen.
    if (exported.TxPower)
        exported.TxPower.set = function (v) { values.TxPower = v; };
    this._values = values;

    this._bus = new dbus.DBusConnection("system");
    this._obj = this._bus.exportObject(this.path, {
        interface: "org.bluez.LEAdvertisement1",
        properties: exported,
        methods: {
            // The adapter is off, or bluetoothd gone.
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

// A promise. It is rejected with BlueZ's error; `btmon` shows which parameter the controller
// did not take.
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

// The power that BlueZ wrote back, else the one that was asked for.
LEAdvertisement.prototype.txPower = function () { return this._values.TxPower; };

// BlueZ reads the values again after PropertiesChanged and makes the set anew in the kernel: a
// "broadcast" one gets another address with it, so a phone sees another device.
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
    // The getters read _values, for the signal too. A value that does not fit its type throws
    // there, and then nothing has changed.
    var before = Object.assign({}, this._values);
    Object.assign(this._values, next);
    try {
        this._obj.propertiesChanged(names);
    } catch (e) {
        Object.assign(this._values, before);
        throw e;
    }
};

// A promise, also for one that was never registered.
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
