// lib/bluez-agent.js — a BlueZ pairing agent (org.bluez.Agent1) over qore:dbus
//
// Qt 6 has no pairing-agent API. BlueZ runs pairing itself but asks an
// agent for every user decision: a passkey or PIN to enter, a passkey to
// show, a numeric comparison to confirm, an authorization. This module
// exports such an agent and registers it with AgentManager1. Handler names
// ARE BlueZ's Agent1 methods (BlueZ's agent-api doc is the manual). See
// plans/025-bluetooth.md (pairing agent).
//
//   var Agent = require("qorejs/bluez-agent").Agent;   // in-tree: "../lib/bluez-agent"
//   var agent = new Agent({
//       Capability: "KeyboardDisplay",          // what this side can do (below)
//       Passkey: 123456,                        // fixed answer to RequestPasskey
//       DisplayPasskey: function (device, passkey, entered) { console.log(passkey); },
//       RequestConfirmation: function (device, passkey) { return true; }
//   });
//   agent.register({ default: true }).then(...);   // RequestDefaultAgent too
//   agent.unregister();
//
// Capability (BlueZ negotiates the pairing method from it): "DisplayOnly",
// "DisplayYesNo", "KeyboardOnly", "NoInputNoOutput", "KeyboardDisplay".
//
// Handlers get the device OBJECT PATH first (addressOf(path) gives the
// address). Each may answer with a value or a Promise of one — the D-Bus
// reply waits until it settles:
//   RequestPasskey(device)              -> number 0..999999
//   RequestPinCode(device)              -> string (legacy BR/EDR, 1..16 chars)
//   RequestConfirmation(device, passkey) / RequestAuthorization(device) /
//   AuthorizeService(device, uuid)      -> true = accept, anything else = reject
//   DisplayPasskey(device, passkey, entered) / DisplayPinCode(device, pin) /
//   Cancel() / Release()                -> return value ignored
// Throw, return or reject with agent.error("Canceled") to answer
// org.bluez.Error.<Name>; any other rejection answers org.bluez.Error.Rejected.
// A missing Request* handler REJECTS — except RequestPasskey / RequestPinCode
// with the fixed Passkey / PinCode option. Pairing nobody approved never
// succeeds by default.
//
// The default agent decides INCOMING pairing (a phone bonding to this host);
// a desktop session usually has one already (GNOME/KDE). register({ default:
// true }) takes over until unregister().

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

// Only a clear yes pairs: a handler that forgot its `return`, or passes on the
// null of a dialog somebody closed, has not said so.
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

// new Agent(spec) — see the header. `bus: "session"` only for tests (BlueZ's
// system-bus policy refuses an out-of-process test caller).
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

// Export without telling BlueZ — register() does both; tests call it alone
// to drive the agent over D-Bus the way BlueZ would.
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

// Promise: RegisterAgent (+ RequestDefaultAgent with { default: true }).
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

// Promise: UnregisterAgent, then the export goes. Idempotent.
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
