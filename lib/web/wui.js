// wui.js — the browser half of `qorejs --serve-web` (plans/wui.md §8 step 4).
// A framework-free DOM patcher: it applies the server's tree frames to real
// elements, relays the events the document handles, and writes input-owned
// values back. Served at /_qore/wui.js out of the binary's resources.
//
// ES5 plus Promise, no object spread (V4 quirk #37) — the same file runs in
// qorejs under test against a minimal fake DOM (tests/tui/wui-dom-check.js),
// injected through `opts.document` / `opts.WebSocket` / `opts.XMLHttpRequest`.
//
//   var app = Wui.connect({ root: document.getElementById("wui") });
//   app.on("status", function (s) { ... });   // connecting|open|closed|unauthorized
//   app.login(token)  app.logout()  app.session()
//
// Frames: see lib/wui/wui-sync.h. The vocabulary — which props exist, how each
// is applied, which DOM event backs which signal and what it carries — arrives
// in the first frame (`schema`), so this file holds no element table.
(function (root) {
    "use strict";

    var DEBOUNCE_MS = 150;      // input-owned text reaches the server debounced (§9.1a)

    function httpBaseOf(url) {
        var m = /^(wss?):\/\/([^/]+)/i.exec(url);
        if (!m) return "";
        return (m[1].toLowerCase() === "wss" ? "https://" : "http://") + m[2];
    }

    function App(opts) {
        opts = opts || {};
        this.doc = opts.document || root.document;
        this.root = opts.root || this.doc.getElementById("wui");
        if (!opts.url) {
            if (typeof location === "undefined") throw new Error("Wui: no page location — pass opts.url");
            opts.url = (location.protocol === "https:" ? "wss://" : "ws://") + location.host + "/wui";
        }
        this.url = opts.url;
        this.httpBase = opts.httpBase || httpBaseOf(this.url);
        this._WS = opts.WebSocket || root.WebSocket;
        this._XHR = opts.XMLHttpRequest ||
                    (typeof XMLHttpRequest !== "undefined" ? XMLHttpRequest : null);
        this._minDelay = opts.minDelay || 250;
        this._maxDelay = opts.maxDelay || 5000;
        this._delay = this._minDelay;
        this._debounce = opts.debounce === undefined ? DEBOUNCE_MS : opts.debounce;

        this.status = "idle";
        this.nodes = {};          // id -> node
        this._tags = {};          // tag -> {props, events} (base merged in)
        this._handlers = {};
        this._ws = null;
        this._retry = null;
        this._stopped = false;
        this._gotFrame = false;
        this._links = [];         // stylesheet <link>s the page added
    }

    // ------------------------------------------------------------ events --

    App.prototype.on = function (evt, fn) {
        var l = this._handlers[evt] || (this._handlers[evt] = []);
        l.push(fn);
        return function () { var i = l.indexOf(fn); if (i >= 0) l.splice(i, 1); };
    };
    App.prototype._emit = function (evt, a, b) {
        (this._handlers[evt] || []).slice().forEach(function (fn) {
            try { fn(a, b); } catch (e) { if (typeof console !== "undefined") console.error(e); }
        });
    };
    App.prototype._setStatus = function (s) {
        if (this.status === s) return;
        this.status = s;
        this._emit("status", s);
    };

    // --------------------------------------------------------- transport --
    // Same rules as device-client.js: jittered backoff; a connect that fails
    // before any frame asks /_qore/session, and a 401 stops with
    // "unauthorized" (a refused upgrade and a down server look identical to a
    // browser); close code 4001 stops too. Every reconnect is a NEW session
    // for now — the server re-dumps and the DOM is rebuilt (§9.13a item 3).

    App.prototype.open = function () { this._stopped = false; this._connect(); return this; };

    App.prototype.close = function () {
        this._stopped = true;
        if (this._retry) { clearTimeout(this._retry); this._retry = null; }
        this._drop();
        this._setStatus("closed");
    };

    App.prototype._connect = function () {
        var self = this, ws;
        this._retry = null;
        this._gotFrame = false;
        this._setStatus("connecting");
        try { ws = new this._WS(this.url); }
        catch (e) { this._scheduleRetry(); return; }
        this._ws = ws;
        ws.onmessage = function (ev) {
            if (self._ws !== ws) return;
            self._gotFrame = true;
            var f;
            try { f = JSON.parse(String(ev.data)); } catch (e) { return; }
            if (f && typeof f === "object") self._frame(f);
        };
        ws.onclose = function (ev) {
            if (self._ws !== ws) return;
            self._ws = null;
            if (self._stopped) return;
            if (ev && ev.code === 4001) { self._stop("unauthorized"); return; }
            self._setStatus("closed");
            if (!self._gotFrame) self._probeThenRetry();
            else self._scheduleRetry();
        };
        ws.onerror = function () {};
    };

    App.prototype._drop = function () {
        var ws = this._ws;
        this._ws = null;
        if (ws) { try { ws.close(1000, "client closed"); } catch (e) {} }
    };

    App.prototype._stop = function (status) {
        this._stopped = true;
        if (this._retry) { clearTimeout(this._retry); this._retry = null; }
        this._drop();
        this._setStatus(status);
    };

    App.prototype._scheduleRetry = function () {
        if (this._stopped || this._retry) return;
        var self = this;
        var d = Math.round(this._delay * (0.75 + Math.random() * 0.5));
        this._delay = Math.min(this._delay * 2, this._maxDelay);
        this._retry = setTimeout(function () { self._connect(); }, d);
    };

    App.prototype._probeThenRetry = function () {
        var self = this;
        if (!this._XHR) { this._scheduleRetry(); return; }
        this._http("GET", "/_qore/session").then(function (r) {
            if (self._stopped) return;
            if (r.status === 401) self._stop("unauthorized");
            else self._scheduleRetry();
        });
    };

    App.prototype._http = function (method, path, body) {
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

    App.prototype.login = function (token) {
        var self = this;
        return this._http("POST", "/_qore/login", { token: String(token || "") }).then(function (r) {
            if (r.status !== 200) {
                var err = new Error(r.status === 401 ? "wrong token"
                                    : (r.body && r.body.error) || ("login failed (" + r.status + ")"));
                err.status = r.status;
                throw err;
            }
            self._drop();
            if (self._retry) { clearTimeout(self._retry); self._retry = null; }
            self._delay = self._minDelay;
            self.open();
            return r.body;
        });
    };

    App.prototype.logout = function () {
        var self = this;
        return this._http("POST", "/_qore/logout").then(function () { self._stop("unauthorized"); });
    };

    App.prototype.session = function () {
        return this._http("GET", "/_qore/session").then(function (r) {
            if (r.body && r.body.auth) return r.body;
            return { auth: r.status === 401 ? "required" : "unknown" };
        });
    };

    App.prototype._send = function (frame) {
        if (!this._ws || this.status !== "open") return false;
        try { this._ws.send(JSON.stringify(frame)); return true; } catch (e) { return false; }
    };

    // ------------------------------------------------------------ frames --

    App.prototype._frame = function (f) {
        switch (f.t) {
        case "schema": this._schema(f.schema || {}); return;
        case "reset":  this._reset(); return;
        case "ins":    this._ins(f); return;
        case "rm":     this._rm(f.id); return;
        case "mv":     this._mv(f); return;
        case "prop":   this._prop(f); return;
        case "focus":
            var fn = this.nodes[f.id];
            if (fn && fn.el.focus) fn.el.focus();
            return;
        case "ready":
            this._delay = this._minDelay;
            this._setStatus("open");
            this._emit("ready");
            return;
        }
    };

    App.prototype._schema = function (s) {
        var tags = {};
        function merge(dst, src) { for (var k in src) dst[k] = src[k]; return dst; }
        var base = s.base || { props: {}, events: {} };
        function spec(extra) {
            return { props: merge(merge({}, base.props), (extra && extra.props) || {}),
                     events: merge(merge({}, base.events), (extra && extra.events) || {}) };
        }
        tags["page"] = spec(s.page);
        var els = s.elements || {};
        for (var name in els) tags[els[name].tag] = spec(els[name]);
        tags[""] = spec(null);
        this._tags = tags;
    };

    App.prototype._reset = function () {
        var self = this;
        Object.keys(this.nodes).forEach(function (id) { self._cancelPending(self.nodes[id]); });
        this.nodes = {};
        var r = this.root;
        while (r.firstChild) r.removeChild(r.firstChild);
        r.className = "";
        r.removeAttribute("style");
        this._links.forEach(function (l) { if (l.parentNode) l.parentNode.removeChild(l); });
        this._links = [];
    };

    App.prototype._ins = function (f) {
        var self = this;
        var isPage = f.tag === "page";
        var el = isPage ? this.root : this.doc.createElement(f.tag);
        var node = { id: f.id, parent: f.parent, tag: f.tag, el: el, page: isPage,
                     spec: this._tags[f.tag] || this._tags[""], kids: [], text: null,
                     values: {}, css: {}, attrs: {}, epoch: {}, pending: {}, timers: {} };
        this.nodes[f.id] = node;
        var props = f.props || {};
        for (var name in props) this._apply(node, name, props[name]);
        this._wireOwned(node);
        (f.listen || []).forEach(function (ev) { self._listen(node, ev); });
        if (!isPage) this._place(node, f.parent, f.index);
    };

    // Insert node.el under parent at `index` among the parent's ELEMENT
    // children (a leading `text` node is not counted).
    App.prototype._place = function (node, parentId, index) {
        var p = this.nodes[parentId];
        if (!p) return;
        node.parent = parentId;
        var i = Math.max(0, Math.min(index, p.kids.length));
        var ref = (i < p.kids.length && this.nodes[p.kids[i]]) ? this.nodes[p.kids[i]].el : null;
        p.kids.splice(i, 0, node.id);
        p.el.insertBefore(node.el, ref);
        // A <select>'s value only sticks once its <option>s exist.
        if (p.values.value !== undefined && p.tag === "select") p.el.value = p.values.value;
    };

    App.prototype._unplace = function (node) {
        var p = this.nodes[node.parent];
        if (p) { var i = p.kids.indexOf(node.id); if (i >= 0) p.kids.splice(i, 1); }
        if (node.el.parentNode) node.el.parentNode.removeChild(node.el);
    };

    App.prototype._rm = function (id) {
        var node = this.nodes[id];
        if (!node) return;
        this._unplace(node);
        var self = this;
        (function drop(n) {
            self._cancelPending(n);
            delete self.nodes[n.id];
            n.kids.forEach(function (k) { if (self.nodes[k]) drop(self.nodes[k]); });
        })(node);
    };

    App.prototype._mv = function (f) {
        var node = this.nodes[f.id];
        if (!node) return;
        this._unplace(node);
        this._place(node, f.parent, f.index);
    };

    App.prototype._prop = function (f) {
        var node = this.nodes[f.id];
        if (!node) return;
        if (f.epoch !== undefined) {
            // A deliberate server write (§9.1a mechanism 2): it wins over
            // whatever the user typed since — drop the pending write-back.
            node.epoch[f.name] = f.epoch;
            this._cancelPending(node, f.name);
        }
        this._apply(node, f.name, f.value);
    };

    // ------------------------------------------------------------ apply --

    App.prototype._apply = function (node, name, value) {
        var spec = node.spec.props[name];
        if (!spec) return;
        var el = node.el;
        node.values[name] = value;
        if (node.page) {
            if (name === "title") { this.doc.title = value || ""; return; }
            if (name === "stylesheets") { this._stylesheets(value || []); return; }
            if (name === "text") return;
        }
        switch (spec.route) {
        case "text":
            if (!node.text) {
                node.text = this.doc.createTextNode("");
                el.insertBefore(node.text, el.firstChild);
            }
            node.text.data = value === null || value === undefined ? "" : String(value);
            return;
        case "class":
            el.className = (value || []).join(" ");
            return;
        case "visible":
            this._display(node);
            return;
        case "css":
            var next = value || {}, prev = node.css, k;
            for (k in prev) if (!(k in next)) el.style[k] = "";
            for (k in next) el.style[k] = next[k];
            node.css = next;
            this._display(node);
            return;
        case "attrs":
            var na = value || {}, pa = node.attrs, a;
            for (a in pa) if (!(a in na)) el.removeAttribute(a);
            for (a in na) setAttr(el, a, na[a]);
            node.attrs = na;
            return;
        case "attr":
            setAttr(el, spec.attrName || name.toLowerCase(), value);
            return;
        case "prop":
            if (value === null || value === undefined) el.removeAttribute(name.toLowerCase());
            else el[name] = value;
            return;
        }
    };

    function setAttr(el, name, value) {
        if (value === null || value === undefined || value === false || value === "")
            el.removeAttribute(name);
        else
            el.setAttribute(name, value === true ? "" : String(value));
    }

    // `visible: false` is an inline display:none, never the [hidden] attribute
    // (§9.4a): an author rule like `.footer { display: flex }` beats [hidden].
    App.prototype._display = function (node) {
        var hidden = node.values.visible === false;
        node.el.style.display = hidden ? "none" : (node.css.display || "");
    };

    App.prototype._stylesheets = function (list) {
        var self = this, head = this.doc.head || this.root;
        this._links.forEach(function (l) { if (l.parentNode) l.parentNode.removeChild(l); });
        this._links = list.map(function (href) {
            var l = self.doc.createElement("link");
            l.setAttribute("rel", "stylesheet");
            l.setAttribute("href", href);
            head.appendChild(l);
            return l;
        });
    };

    // ------------------------------------------------------- input-owned --
    // The browser is authoritative for an owned value while the user edits
    // (§9.1a): text goes up debounced, a checkbox/select change at once, each
    // tagged with the last epoch this client saw. Server echoes never arrive
    // (provenance), so an incoming value is always deliberate and applies even
    // to a focused input.

    App.prototype._wireOwned = function (node) {
        var self = this, el = node.el, props = node.spec.props;
        if (props.value && props.value.owned) {
            var immediate = node.tag === "select";
            el.addEventListener(immediate ? "change" : "input", function () {
                if (el.type === "checkbox" || el.type === "radio") return;   // `checked` is theirs
                self._queueSet(node, "value", el.value, immediate ? 0 : self._debounce);
            });
        }
        if (props.checked && props.checked.owned) {
            el.addEventListener("change", function () {
                self._queueSet(node, "checked", !!el.checked, 0);
            });
        }
    };

    App.prototype._queueSet = function (node, name, value, delay) {
        var self = this;
        node.pending[name] = value;
        if (node.timers[name]) clearTimeout(node.timers[name]);
        node.timers[name] = null;
        if (delay > 0) node.timers[name] = setTimeout(function () { self._flush(node, name); }, delay);
        else this._flush(node, name);
    };

    App.prototype._flush = function (node, name) {
        if (node.timers[name]) { clearTimeout(node.timers[name]); node.timers[name] = null; }
        if (!(name in node.pending)) return;
        var v = node.pending[name];
        delete node.pending[name];
        this._send({ t: "set", id: node.id, name: name, value: v, epoch: node.epoch[name] || 0 });
    };

    App.prototype._cancelPending = function (node, name) {
        var names = name ? [name] : Object.keys(node.pending);
        names.forEach(function (n) {
            if (node.timers[n]) { clearTimeout(node.timers[n]); node.timers[n] = null; }
            delete node.pending[n];
        });
    };

    // ------------------------------------------------------------ events --

    var EXTRACT = {
        value:     function (el) { return String(el.value === undefined ? "" : el.value); },
        checked:   function (el) { return !!el.checked; },
        key:       function (el, e) { return String(e.key || ""); },
        modifiers: function (el, e) {
            return (e.shiftKey ? 1 : 0) | (e.ctrlKey ? 2 : 0) | (e.altKey ? 4 : 0) | (e.metaKey ? 8 : 0);
        }
    };
    // Default actions the server cannot decide in time (§9.5a rule 5): a
    // handled click, submit or key is the document's, not the browser's.
    var PREVENT = { click: true, submit: true };

    App.prototype._listen = function (node, name) {
        var self = this, ev = node.spec.events[name];
        if (!ev) return;
        node.el.addEventListener(ev.dom, function (e) {
            if (ev.key && e.key !== ev.key) return;
            if ((PREVENT[ev.dom] || ev.key) && e.preventDefault) e.preventDefault();
            if (self.status !== "open") return;        // the veil drops input (§9.13a)
            // The value an event carries and the property write-back must not
            // race: flush this node's pending writes first.
            Object.keys(node.pending).forEach(function (n) { self._flush(node, n); });
            var args = (ev.args || []).map(function (a) {
                var x = EXTRACT[a[0]];
                return x ? x(node.el, e) : null;
            });
            self._send({ t: "ev", id: node.id, name: name, args: args });
        });
    };

    var Wui = {
        App: App,
        connect: function (opts) { return new App(opts).open(); }
    };
    if (typeof module !== "undefined" && module.exports) module.exports = Wui;
    else root.Wui = Wui;
})(typeof window !== "undefined" ? window : this);
