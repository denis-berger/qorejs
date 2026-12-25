// device-client.js — a browser client for the qorejs STATE seam
// (`qorejs --serve-state device.qml`), plans/020-wui.md §11.1 ("rung 0").
//
// Served by the device host at /_qore/device-client.js (qrc-embedded, so an
// installed qorejs needs no lib/ on disk). Framework-free, one file, ES5 plus
// Promise: the same file is `require`d by qorejs under test (V4 has no
// async/await, quirk #2, and no object spread, quirk #37 — so neither appears
// here), with a browser-WebSocket shim injected through `opts.WebSocket`.
//
//   var dev = DeviceClient.connect();            // ws(s)://<page host>/device
//   dev.on("ready", function (iface, state) { ... });   // every (re)connect
//   dev.watch("cpuTemperature", function (v) { ... });  // now + on change
//   dev.set("ledOn", true);
//   dev.call("echo", "a", "b").then(function (v) { ... });
//
// Wire (see app/qorejs/serve-state-host.js — this is a second implementation of
// it, which is what keeps the protocol honest):
//   down: iface, dump, prop, sig, ret, error, log, welcome, pong
//   up:   call, set, logfilter, ping (answered with `pong`: opts.idle ms of silence
//         and opts.answer ms without an answer, and the device counts as gone)
//
// Reconnect follows the qorejs client's rules: the interface hash seen on the
// FIRST connect is the contract. A reconnect onto the same hash RESUMES (the
// dump refreshes `state`, then "ready" fires again); a different hash means the
// device's interface changed under the page — status "changed", the socket is
// closed and reconnecting stops (the page's controls were built for the old
// one). An `unauthorized` error also stops: retrying a refused identity is a
// hot loop, not a recovery.
//
// Login (plans/020-wui.md §9.9a): on a device with credentials configured, the
// WebSocket upgrade needs a session cookie, which `login(token)` obtains from
// /_qore/login (HttpOnly — page script never holds the credential after the
// call). A browser's WebSocket API reports a refused upgrade exactly like a
// device that is down (close 1006, nothing else), so after a connect that
// fails BEFORE any frame arrives the client asks GET /_qore/session: a 401
// means "log in" (status "unauthorized", retrying stops) and anything else
// means "keep retrying". `login()` resumes connecting on success.
//
// Local writes are optimistic: the device does not echo an accepted `set` back
// to its writer (provenance, wui §9.1a), so `set` updates `state` and fires
// "prop" itself. A value the device clamped, rounded or refused comes back as
// an ordinary `prop` frame and replaces it. A write the projection marks
// non-writable throws before anything is sent.
(function (root) {
    "use strict";

    var STATUS_EVENTS = ["status", "ready", "prop", "signal", "log", "error",
                         "welcome", "interfaceChanged"];

    function defaultUrl() {
        if (typeof location === "undefined")
            throw new Error("DeviceClient: no page location — pass opts.url");
        var scheme = (location.protocol === "https:") ? "wss://" : "ws://";
        return scheme + location.host + "/device";
    }

    function Client(opts) {
        opts = opts || {};
        this.url = opts.url || defaultUrl();
        this._WS = opts.WebSocket || root.WebSocket;
        if (!this._WS) throw new Error("DeviceClient: no WebSocket implementation");
        this._minDelay = opts.minDelay || 250;
        this._maxDelay = opts.maxDelay || 5000;
        // Silence after which the device is asked for a sign of life (0: never), and
        // how long it may take to answer.
        this._idle = opts.idle === undefined ? 10000 : opts.idle;
        this._answer = opts.answer === undefined ? 5000 : opts.answer;
        this._watch = null;       // the timer of the next question, or of its answer
        this._answers = false;    // answered on this connection: silence means something
        this._heard = false;      // a frame came since the last question
        this._heardAt = 0;

        this.status = "idle";     // idle|connecting|open|closed|unauthorized|changed
        this.name = "";           // proxy type name the device publishes
        this.hash = "";           // interface hash pinned on the first connect
        this.iface = null;        // {typeName, properties, signals, methods, enums}
        this.state = {};          // property name -> last known value
        this.principal = null;    // from `welcome`, on an authz host
        this.role = null;

        this._ws = null;
        this._handlers = {};
        this._pending = {};       // rid -> {resolve, reject}
        this._rid = 0;
        this._delay = this._minDelay;
        this._retry = null;
        this._stopped = false;
        this._props = {};         // name -> PropertyDesc (current projection)
        this._methods = {};
        this._logFilter = opts.logFilter || null;
        this._ifaceSeen = false;  // this connection delivered an iface frame
        this._gotFrame = false;   // this connection delivered ANY frame
        this._XHR = opts.XMLHttpRequest ||
                    (typeof XMLHttpRequest !== "undefined" ? XMLHttpRequest : null);
        this.httpBase = opts.httpBase || httpBaseOf(this.url);
    }

    // ws://host:port/device -> http://host:port (wss -> https).
    function httpBaseOf(url) {
        var m = /^(wss?):\/\/([^/]+)/i.exec(url);
        if (!m) return "";
        return (m[1].toLowerCase() === "wss" ? "https://" : "http://") + m[2];
    }

    // ------------------------------------------------------------ events --

    Client.prototype.on = function (evt, fn) {
        if (STATUS_EVENTS.indexOf(evt) < 0)
            throw new Error("DeviceClient.on: unknown event '" + evt + "'");
        var list = this._handlers[evt] || (this._handlers[evt] = []);
        list.push(fn);
        var self = this;
        return function off() {
            var l = self._handlers[evt] || [];
            var i = l.indexOf(fn);
            if (i >= 0) l.splice(i, 1);
        };
    };

    Client.prototype._emit = function (evt) {
        var args = Array.prototype.slice.call(arguments, 1);
        var list = (this._handlers[evt] || []).slice();
        for (var i = 0; i < list.length; i++) {
            // A throwing page handler must not take the protocol down with it:
            // the frame loop would stop mid-dump and leave `state` half-applied.
            try { list[i].apply(null, args); }
            catch (e) { if (typeof console !== "undefined") console.error(e); }
        }
        return list.length;
    };

    // One property: called now if the value is known, then on every change.
    Client.prototype.watch = function (name, fn) {
        if (Object.prototype.hasOwnProperty.call(this.state, name)) fn(this.state[name]);
        return this.on("prop", function (n, v) { if (n === name) fn(v); });
    };

    Client.prototype._setStatus = function (s) {
        if (this.status === s) return;
        this.status = s;
        this._emit("status", s);
    };

    // --------------------------------------------------------- transport --

    Client.prototype.open = function () {
        this._stopped = false;
        if (!this._ws) this._connect();
        return this;
    };

    Client.prototype.close = function () {
        this._stopped = true;
        if (this._retry) { clearTimeout(this._retry); this._retry = null; }
        this._drop();
        this._setStatus("closed");
    };

    Client.prototype._connect = function () {
        var self = this;
        if (this._retry) { clearTimeout(this._retry); this._retry = null; }
        this._ifaceSeen = false;
        this._gotFrame = false;
        this._answers = false;
        this._setStatus("connecting");
        var ws;
        try { ws = new this._WS(this.url); }
        catch (e) { this._scheduleRetry(); return; }
        this._ws = ws;
        ws.onmessage = function (ev) {
            if (self._ws !== ws) return;
            self._gotFrame = true;
            self._heard = true;
            self._heardAt = Date.now();
            self._frame(ev.data);
        };
        ws.onclose = function (ev) {
            if (self._ws !== ws) return;          // superseded / dropped on purpose
            self._drop();
            if (self._stopped) return;
            // 4001 is the device's identity refusal (bad token, or no `hello`
            // within its window on an authz host) — sometimes with no error
            // frame first. Retrying would only be refused again.
            if (ev && ev.code === 4001) { self._stop("unauthorized"); return; }
            self._setStatus("closed");
            // Refused before a single frame: maybe a login is needed (see top).
            if (!self._gotFrame) self._probeThenRetry();
            else self._scheduleRetry();
        };
        // onerror is always followed by onclose in the WebSocket API; the
        // close path owns the retry, so there is nothing to do here.
        ws.onerror = function () {};
    };

    // Is anybody still there? A device that lost power or left the network closes
    // nothing, and the browser finds out after minutes: the page would go on showing
    // old values as current. So a quiet connection is asked (`ping`), and one that
    // does not answer is given up. A device that never answered one does not know
    // the question, and is left alone.
    Client.prototype._keepWatch = function () {
        var self = this;
        clearTimeout(this._watch);
        this._watch = null;
        if (!this._idle || this.status !== "open") return;
        var quiet = Math.max(0, Date.now() - this._heardAt);
        this._watch = setTimeout(function () {
            if (Date.now() - self._heardAt < self._idle) self._keepWatch();
            else self._ask(false);
        }, Math.max(this._idle - quiet, this._idle / 10));
    };

    Client.prototype._ask = function (again) {
        var self = this, asked = Date.now();
        this._heard = false;
        try { this._send({ t: "ping" }); } catch (e) { return; }
        clearTimeout(this._watch);
        this._watch = setTimeout(function () {
            if (!self._answers) self._watch = null;
            else if (self._heard) self._keepWatch();
            // Much too late: this page was suspended, and the answer may be waiting.
            else if (!again && Date.now() - asked > 3 * self._answer) self._ask(true);
            else {
                self._drop();
                self._setStatus("closed");
                self._scheduleRetry();
            }
        }, this._answer);
    };

    Client.prototype._drop = function () {
        var ws = this._ws;
        this._ws = null;
        clearTimeout(this._watch);
        this._watch = null;
        this._failPending("disconnected");
        if (ws) { try { ws.close(1000, "client closed"); } catch (e) {} }
    };

    Client.prototype._stop = function (status) {
        this._stopped = true;
        if (this._retry) { clearTimeout(this._retry); this._retry = null; }
        this._drop();
        this._setStatus(status);
    };

    Client.prototype._scheduleRetry = function () {
        if (this._stopped || this._retry) return;
        var self = this;
        // Jittered exponential backoff: N tabs reconnecting to a rebooted device
        // should not arrive in lockstep.
        var d = Math.round(this._delay * (0.75 + Math.random() * 0.5));
        this._delay = Math.min(this._delay * 2, this._maxDelay);
        this._retry = setTimeout(function () { self._connect(); }, d);
    };

    Client.prototype._probeThenRetry = function () {
        var self = this;
        if (!this._XHR) { this._scheduleRetry(); return; }
        this._http("GET", "/_qore/session").then(function (r) {
            if (self._stopped || self._ws) return;      // meanwhile opened again: an old answer
            if (r.status === 401) self._stop("unauthorized");
            else self._scheduleRetry();
        });
    };

    // A same-origin JSON request. Resolves {status, body} — never rejects: a
    // device that is down is status 0, which callers treat as "not a 401".
    Client.prototype._http = function (method, path, body) {
        var XHR = this._XHR, url = this.httpBase + path;
        return new Promise(function (resolve) {
            if (!XHR) return resolve({ status: 0, body: null });
            var x;
            try {
                x = new XHR();
                x.open(method, url);
                if (body !== undefined) x.setRequestHeader("Content-Type", "application/json");
            } catch (e) { return resolve({ status: 0, body: null }); }
            x.onreadystatechange = function () {
                if (x.readyState !== 4) return;
                var parsed = null;
                try { parsed = JSON.parse(x.responseText); } catch (e) {}
                resolve({ status: x.status, body: parsed });
            };
            try { x.send(body === undefined ? null : JSON.stringify(body)); }
            catch (e) { resolve({ status: 0, body: null }); }
        });
    };

    Client.prototype._send = function (frame) {
        if (!this._ws || this.status !== "open")
            throw new Error("DeviceClient: not connected");
        this._ws.send(JSON.stringify(frame));
    };

    Client.prototype._failPending = function (why) {
        var p = this._pending;
        this._pending = {};
        for (var rid in p) p[rid].reject(new Error(why));
    };

    // ------------------------------------------------------------ frames --

    Client.prototype._frame = function (text) {
        var f;
        try { f = JSON.parse(String(text)); } catch (e) { return; }
        if (!f || typeof f !== "object") return;

        switch (f.t) {
        case "welcome":
            this.principal = f.principal || null;
            this.role = f.role || null;
            this._emit("welcome", f);
            return;

        case "iface":
            this._ifaceSeen = true;
            if (this.hash && f.hash !== this.hash) {
                var old = this.hash;
                this._stop("changed");
                this._emit("interfaceChanged", f.hash, old);
                return;
            }
            this.hash = f.hash;
            this.name = f.name || "";
            this.iface = f.iface || { properties: [], signals: [], methods: [], enums: [] };
            this._props = {};
            this._methods = {};
            var i;
            for (i = 0; i < this.iface.properties.length; i++)
                this._props[this.iface.properties[i].name] = this.iface.properties[i];
            for (i = 0; i < this.iface.methods.length; i++)
                this._methods[this.iface.methods[i].name] = this.iface.methods[i];
            return;

        case "dump":
            // The dump completes the handshake: from here the client is live.
            if (!this._ifaceSeen) return;
            this.state = {};
            for (var k in f.props) this.state[k] = f.props[k];
            this._delay = this._minDelay;       // a full handshake resets backoff
            this._setStatus("open");
            if (this._logFilter) {
                try { this._send(this._logFilterFrame()); } catch (e) {}
            }
            if (this._idle) this._ask(false);
            this._emit("ready", this.iface, this.state);
            for (var n in this.state) this._emit("prop", n, this.state[n], true);
            return;

        case "pong":
            this._answers = true;
            this._keepWatch();
            return;

        case "prop":
            this.state[f.name] = f.value;
            this._emit("prop", f.name, f.value, true);
            return;

        case "sig":
            this._emit("signal", f.name, f.args || []);
            return;

        case "ret":
            var p = this._pending[f.rid];
            if (!p) return;
            delete this._pending[f.rid];
            if (f.error) p.reject(new Error(f.error));
            else p.resolve(f.value);
            return;

        case "log":
            if (f.rec) this._emit("log", f.rec);
            return;

        case "error":
            this._emit("error", { code: f.code || "", name: f.name || "", msg: f.msg || "" });
            if (f.code === "unauthorized") this._stop("unauthorized");
            return;
        }
    };

    // --------------------------------------------------------------- API --

    Client.prototype.set = function (name, value) {
        var d = this._props[name];
        if (!d) throw new TypeError("DeviceClient.set: no property '" + name + "'");
        if (!d.writable) throw new TypeError("DeviceClient.set: '" + name + "' is read-only");
        this._send({ t: "set", id: 0, name: name, value: value });
        // Optimistic: the device does not echo a peer's own write back.
        this.state[name] = value;
        this._emit("prop", name, value, false);
    };

    Client.prototype.call = function (method) {
        var args = Array.prototype.slice.call(arguments, 1);
        var self = this;
        return new Promise(function (resolve, reject) {
            if (!self._methods[method])
                return reject(new TypeError("DeviceClient.call: no method '" + method + "'"));
            var rid = ++self._rid;
            self._pending[rid] = { resolve: resolve, reject: reject };
            try {
                self._send({ t: "call", rid: rid, id: 0, method: method, args: args });
            } catch (e) {
                delete self._pending[rid];
                reject(e);
            }
        });
    };

    // Narrow this client's log subscription at the DEVICE (the filter lives in
    // the peer's own backend there). Remembered and re-sent on every reconnect.
    Client.prototype.logFilter = function (defaultLevel, filters) {
        this._logFilter = { "default": defaultLevel || "", filters: filters || {} };
        if (this.status === "open") this._send(this._logFilterFrame());
    };

    Client.prototype._logFilterFrame = function () {
        return { t: "logfilter", "default": this._logFilter["default"],
                 filters: this._logFilter.filters };
    };

    // Trade a credential for the session cookie, then (re)connect. Resolves
    // {principal, role}; rejects with err.status 401 for a wrong token, 404 on a
    // device with no credentials configured (nothing to log in to).
    Client.prototype.login = function (token) {
        var self = this;
        return this._http("POST", "/_qore/login", { token: String(token || "") }).then(function (r) {
            if (r.status !== 200) {
                var err = new Error(r.status === 401 ? "wrong token"
                                    : (r.body && r.body.error) || ("login failed (" + r.status + ")"));
                err.status = r.status;
                throw err;
            }
            // A socket that is already open (or opening) was admitted under the
            // old cookie; drop it so the device sees the new identity.
            self._drop();
            if (self._retry) { clearTimeout(self._retry); self._retry = null; }
            self._delay = self._minDelay;
            self.open();
            return r.body;
        });
    };

    // Clear the session cookie and stop: status "unauthorized", like a refusal.
    // Only the device can expire the cookie: rejects without its word (err.status),
    // and the client is still logged in.
    Client.prototype.logout = function () {
        var self = this;
        return this._http("POST", "/_qore/logout").then(function (r) {
            if (r.status !== 200) {
                var err = new Error(r.status ? "logout failed (" + r.status + ")" : "the device cannot be reached");
                err.status = r.status;
                throw err;
            }
            self._stop("unauthorized");
        });
    };

    // {auth: "none" | "session" | "required", principal?, role?}; auth is
    // "unknown" when the device could not be asked.
    Client.prototype.session = function () {
        return this._http("GET", "/_qore/session").then(function (r) {
            if (r.body && r.body.auth) return r.body;
            return { auth: r.status === 401 ? "required" : "unknown" };
        });
    };

    // Descriptor helpers for a page that renders from the interface.
    Client.prototype.property = function (name) { return this._props[name] || null; };
    Client.prototype.method = function (name) { return this._methods[name] || null; };

    var DeviceClient = {
        Client: Client,
        connect: function (opts) { return new Client(opts).open(); }
    };

    if (typeof module !== "undefined" && module.exports) module.exports = DeviceClient;
    else root.DeviceClient = DeviceClient;
})(typeof window !== "undefined" ? window : this);
