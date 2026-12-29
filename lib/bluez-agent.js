// lib/bluez-agent.js — a pairing agent through BlueZ's D-Bus interface; Qt 6 has none. How to
// use it: docs/qorejs/06-qore-namespace.md, "Pairing agent". The handlers have the names of the
// methods of org.bluez.Agent1.
//
//   var Agent = require("qorejs/bluez-agent").Agent;
//   var agent = new Agent({
//       Capability: "KeyboardDisplay",          // or DisplayOnly, DisplayYesNo, KeyboardOnly,
//                                               // NoInputNoOutput
//       Passkey: 123456,                        // fixed answer to RequestPasskey
//       DisplayPasskey: function (device, passkey, entered) { console.log(passkey); },
//       RequestConfirmation: function (device, passkey) { return true; }
//   });
//   agent.register({ default: true }).then(...);   // also for pairing that others begin
//   agent.unregister();
//
// `device` is an object path, see addressOf(). A handler answers with a value or a promise of
// one; what it throws or rejects with is the error. A request without a handler is refused:
// nothing pairs that nobody has said yes to.

var dbus = require("qore:dbus");
var common = require("./bluez-common");
var error = common.error, isError = common.isError;

var nextAgent = 0;

var CAPABILITIES = ["DisplayOnly", "DisplayYesNo", "KeyboardOnly", "NoInputNoOutput",
                    "KeyboardDisplay"];
var HANDLERS = ["RequestPasskey", "RequestPinCode", "RequestConfirmation",
                "RequestAuthorization", "AuthorizeService", "DisplayPasskey",
                "DisplayPinCode", "Cancel", "Release"];

// "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF" -> "AA:BB:CC:DD:EE:FF"
function addressOf(path) {
    var m = /\/dev_([0-9A-Fa-f_]{17})$/.exec(String(path));
    return m ? m[1].replace(/_/g, ":") : "";
}

// Only a clear yes counts: a handler that forgot its `return`, or passes on the null of a
// dialog that was closed, has not said so.
function accept(v) {
    if (v === true) return undefined;
    if (isError(v)) return v;
    return error("Rejected", v === false ? "" : "the handler did not answer true");
}

function passkey(v) {
    if (isError(v)) return v;
    if (typeof v !== "number" || v !== Math.floor(v) || v < 0 || v > 999999)
        return error("Rejected", "passkey must be an integer 0..999999, got " + v);
    return v;
}

function pinCode(v) {
    if (isError(v)) return v;
    if (typeof v !== "string" || v.length < 1 || v.length > 16)
        return error("Rejected", "PIN code must be a string of 1..16 characters");
    return v;
}

// `bus: "session"` is for tests, BlueZ's policy refuses them on the system bus.
function Agent(spec) {
    spec = spec || {};
    var allowed = HANDLERS.concat(["Capability", "Passkey", "PinCode", "bus"]);
    Object.keys(spec).forEach(function (k) {
        if (allowed.indexOf(k) < 0)
            throw new TypeError("bluez-agent: unknown option '" + k + "' (allowed: " +
                                allowed.join(", ") + ")");
    });
    this.capability = spec.Capability || "KeyboardDisplay";
    if (CAPABILITIES.indexOf(this.capability) < 0)
        throw new TypeError("bluez-agent: Capability must be one of " + CAPABILITIES.join(", "));
    if (spec.Passkey !== undefined && isError(passkey(spec.Passkey)))
        throw new TypeError("bluez-agent: Passkey must be an integer 0..999999");
    if (spec.PinCode !== undefined && isError(pinCode(spec.PinCode)))
        throw new TypeError("bluez-agent: PinCode must be a string of 1..16 characters");
    HANDLERS.forEach(function (h) {
        if (spec[h] !== undefined && typeof spec[h] !== "function")
            throw new TypeError("bluez-agent: " + h + " must be a function");
    });
    this.path = "/io/qorejs/agent" + (nextAgent++);
    this.onRelease = null;     // function () — BlueZ dropped the agent
    this._spec = spec;
    this._bus = new dbus.DBusConnection(spec.bus || "system");
    this._obj = null;
    this._registered = false;
    this._queue = new common.Queue();
}

Agent.prototype._methods = function () {
    var spec = this._spec, self = this;
    function request(name, fixed, check) {
        return function () {
            var args = Array.prototype.slice.call(arguments);
            var reply = args.pop();
            common.settle(function () {
                return spec[name] ? spec[name].apply(null, args)
                     : fixed !== undefined ? fixed
                     : error("Rejected", "no " + name + " handler");
            }, reply, check, "Rejected");
        };
    }
    function notice(name, extra) {
        return function () {
            if (extra) extra();
            if (spec[name]) spec[name].apply(null, arguments);
        };
    }
    return {
        RequestPasskey:       { in: "o", out: "u", async: true,
                                call: request("RequestPasskey", spec.Passkey, passkey) },
        RequestPinCode:       { in: "o", out: "s", async: true,
                                call: request("RequestPinCode", spec.PinCode, pinCode) },
        RequestConfirmation:  { in: "ou", async: true,
                                call: request("RequestConfirmation", undefined, accept) },
        RequestAuthorization: { in: "o", async: true,
                                call: request("RequestAuthorization", undefined, accept) },
        AuthorizeService:     { in: "os", async: true,
                                call: request("AuthorizeService", undefined, accept) },
        DisplayPasskey:       { in: "ouq", call: notice("DisplayPasskey") },
        DisplayPinCode:       { in: "os", call: notice("DisplayPinCode") },
        Cancel:               { call: notice("Cancel") },
        Release:              { call: notice("Release", function () {
            self._teardown();
            if (self.onRelease) self.onRelease();
        }) }
    };
};

// Without a word to BlueZ: a test then calls the agent as BlueZ would.
Agent.prototype._export = function () {
    if (this._obj) return;
    this._obj = this._bus.exportObject(this.path, {
        interface: "org.bluez.Agent1",
        methods: this._methods()
    });
};

Agent.prototype._teardown = function () {
    if (this._obj) this._obj.unregister();
    this._obj = null;
    this._registered = false;
};

function managerCall(method, args, sig) {
    return common.managerCall("/org/bluez", "org.bluez.AgentManager1", method, args, sig);
}

Agent.prototype.register = function (opts) {
    var self = this;
    opts = opts || {};
    return this._queue.run(function () {
        if (self._registered) return self;
        self._export();
        return managerCall("RegisterAgent", [self.path, self.capability], "os").then(function () {
            self._registered = true;
            if (!opts.default) return self;
            return managerCall("RequestDefaultAgent", [self.path], "o").then(function () {
                return self;
            }, function (e) {
                function refused() { throw e; }
                return self._leave().then(refused, refused);
            });
        }, function (e) {
            self._teardown();
            throw e;
        });
    });
};

Agent.prototype.unregister = function () {
    var self = this;
    return this._queue.run(function () {
        if (self._registered) return self._leave();
        self._teardown();
        return undefined;
    });
};

Agent.prototype._leave = function () {
    var self = this;
    return managerCall("UnregisterAgent", [this.path], "o").then(function () {
        self._teardown();
    }, function (e) {
        self._teardown();
        throw e;
    });
};

Agent.prototype.error = error;

module.exports = {
    Agent: Agent,
    error: error,
    addressOf: addressOf,
    CAPABILITIES: CAPABILITIES
};
