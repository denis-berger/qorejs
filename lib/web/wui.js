// wui.js — the browser half of `qorejs --serve-web` (plans/020-wui.md §8 step 4).
// A framework-free DOM patcher: it applies the server's tree frames to real
// elements, relays the events the document handles, and writes input-owned
// values back. Served at /_qore/wui.js out of the binary's resources.
//
// ES5 plus Promise, no object spread (V4 quirk #37) — the same file runs in
// qorejs under test against a minimal fake DOM (tests/tui/wui-dom-check.js),
// injected through `opts.document` / `opts.WebSocket` / `opts.XMLHttpRequest`
// / `opts.fetch` / `opts.window` (location, history, matchMedia, sessionStorage, and the
// popstate/hashchange events).
//
//   var app = Wui.connect({ root: document.getElementById("wui") });
//   app.on("status", function (s) { ... });   // connecting|open|closed|unauthorized|replaced|ended
//   app.login(token)  app.logout()  app.session()
// Options: `idle` / `answer` (ms) — after that much silence the server is asked for a
// sign of life ({t:"ping"}), and given up when none ({t:"pong"}) comes; idle 0: never.
// `asset` (function url -> url) — where a stylesheet or script the document names is
// loaded from, for a page that is not at the root of the app (site/pane.js).
//
// Client hooks (plans/020-wui.md §9.8a) — browser code for what a tree cannot say
// (scroll a log, hand a <canvas> to a chart library, the clipboard). A script
// the page lists in `Page.scripts` registers them by name:
//
//   Wui.hook("tail", {
//       mounted:   function () { ... this.el ... },  // the node is in the DOM
//       updated:   function () { ... },  // its props or children changed
//       destroyed: function () { ... },  // it left the DOM
//       received:  function (name, data) { ... },    // Element.push(name, data)
//       resumed:   function () { ... }   // the session came back after a drop
//   });
//
// and `Div { hook: "tail" }` attaches one instance per node (`this` — created
// with Object.create, so it keeps per-node state). `this.emit(name, data)`
// fires a signal the document declared on that element (`signal picked(var
// p)`), checked by the server like any event; a hook never writes a property.
// mounted/updated run batched on the next animation frame, after the frames
// that caused them; received runs at once (after mounted, if that is pending).
// resumed runs once the re-dump of a resumed session is applied, on every hook
// that survived it (adopt-and-patch keeps the instance): what it emitted
// while the socket was down was lost, so a hook reporting browser state
// (plans/020-wui.md §9.12a) sends it again.
//
// Frames: see lib/wui/wui-sync.h. The vocabulary — which props exist, how each
// is applied, which DOM event backs which signal and what it carries — arrives
// in the first frame (`schema`), so this file holds no element table.
(function (root) {
    "use strict";

    var DEBOUNCE_MS = 150;      // input-owned text reaches the server debounced (§9.1a)
    var IDLE_MS = 10000;        // silence after which the server is asked for a sign of life
    var ANSWER_MS = 5000;       // … and how long it may take to answer
    var HOOKS = {};             // name -> hook definition (Wui.hook)
    var APPS = [];              // every App, so a late Wui.hook mounts what waits for it
    var MAX_QUEUED_PUSHES = 100;

    function complain(what, e) {
        if (typeof console !== "undefined") console.error("Wui: " + what + ": " + (e && e.message || e));
    }

    function httpBaseOf(url) {
        var m = /^(wss?):\/\/([^/]+)/i.exec(url);
        if (!m) return "";
        return (m[1].toLowerCase() === "wss" ? "https://" : "http://") + m[2];
    }

    function App(opts) {
        var self = this;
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
        this._idle = opts.idle === undefined ? IDLE_MS : opts.idle;      // 0: never ask
        this._answer = opts.answer === undefined ? ANSWER_MS : opts.answer;
        this._watch = null;       // the timer of the next question, or of its answer
        this._answers = false;    // answered on this connection: silence means something
        this._heard = false;      // a frame came since the last question
        this._heardAt = 0;
        this._asset = opts.asset || function (url) { return url; };

        var win = opts.window || (typeof window !== "undefined" ? window : null);
        this.win = win;
        this._storage = opts.storage || (win && (function () {
            try { return win.sessionStorage; } catch (e) { return null; }
        })());
        this._sidKey = "wui-session:" + this.url;
        // What the server put in the page (§9.13b): `boot.state` is the
        // document it rendered, `boot.session` the session it rendered it from
        // — this tab's now, whatever an older page of it held.
        var boot = opts.boot || null;
        this._loginInFront = !!boot && boot.login === "proxy";
        this._fetch = opts.fetch || (typeof fetch === "function" ? fetch : null);
        this._cookies = boot && typeof boot.cookies === "string" ? boot.cookies : null;
        this._sid = boot && boot.session ? boot.session : this._load();
        this._resumed = false;
        this._route = null;       // "hash" | "path" while the page has a Router
        this._mql = [];           // the Viewport's media queries
        this._onMedia = function () { self._tellBp(); };
        this._bp = -2;
        this._listenLocation();

        this.status = "idle";
        this.nodes = {};          // id -> node
        this._tags = {};          // tag -> {props, events} (base merged in)
        this._handlers = {};
        this._ws = null;
        this._retry = null;
        this._stopped = false;
        this._gotFrame = false;
        this._links = {};         // href -> the stylesheet <link> in <head>
        this._styled = {};        // node id -> true: the node declares `styles`
        this._lastStyled = 0;     // the highest id that ever did
        this._elementSheets = {}; // href -> true: in <head> because of an element
        this._pageSheets = [];    // Page.stylesheets, as last sent
        this._scripts = {};       // src -> true: scripts cannot be unloaded, so never twice
        this._failed = {};        // src -> how often it failed to load
        this._selects = {};       // node id -> <select> whose options changed
        this._hookDirty = {};     // node id -> true: mounted/updated due
        this._hookTimer = null;
        this.hydrated = false;    // showing server-rendered DOM not yet confirmed by a dump
        this._hydrating = null;
        if (boot && boot.session) this._save(boot.session);
        if (boot && boot.state) this._hydrate(boot.state);
        // A hash route rendered from the remembered location may be stale (the
        // fragment never reaches the GET): when the address bar disagrees, the
        // render is a guess — keep the veil up until `env` corrects it.
        if (this.hydrated && typeof (boot && boot.loc) === "string") {
            var l = this.win && this.win.location;
            if (boot.loc !== ((l && l.hash) || "")) this.hydrated = false;
        }
        if (boot && boot.ssr) this._keepAcrossReload();
        // A hidden page gets no animation frame: what waits for one runs now.
        if (this.doc.addEventListener) this.doc.addEventListener("visibilitychange", function () {
            if (self._hidden() && self._hookTimer) setTimeout(self._hookTimer, 0);
        });
        APPS.push(this);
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
    // browser); close code 4001 stops too. Where a web server in front does the
    // login (`boot.login` is "proxy"), that one may answer: see _loggedOut().

    App.prototype.open = function () {
        this._stopped = false;
        if (!this._ws) this._connect();
        return this;
    };

    App.prototype.close = function () {
        this._stopped = true;
        if (this._retry) { clearTimeout(this._retry); this._retry = null; }
        this._drop();
        this._setStatus("closed");
    };

    // The session id (§9.13a): kept per tab (sessionStorage), presented on
    // every reconnect so a blip or a reload resumes the same document.
    App.prototype._load = function () {
        try { return (this._storage && this._storage.getItem(this._sidKey)) || ""; }
        catch (e) { return ""; }
    };
    App.prototype._save = function (id) {
        this._sid = id || "";
        try {
            if (!this._storage) return;
            if (id) this._storage.setItem(this._sidKey, id);
            else this._storage.removeItem(this._sidKey);
        } catch (e) {}
    };

    App.prototype._connect = function () {
        var self = this, ws;
        if (this._retry) { clearTimeout(this._retry); this._retry = null; }
        this._gotFrame = false;
        this._answers = false;
        this._setStatus("connecting");
        var url = this.url;
        if (this._sid) url += (url.indexOf("?") < 0 ? "?" : "&") + "resume=" + encodeURIComponent(this._sid);
        try { ws = new this._WS(url); }
        catch (e) { this._scheduleRetry(); return; }
        this._ws = ws;
        ws.onmessage = function (ev) {
            if (self._ws !== ws) return;
            self._gotFrame = true;
            self._heard = true;
            self._heardAt = Date.now();
            var f;
            try { f = JSON.parse(String(ev.data)); } catch (e) { return; }
            if (f && typeof f === "object") self._frame(f);
        };
        ws.onclose = function (ev) {
            if (self._ws !== ws) return;
            self._drop();
            if (self._stopped) return;
            if (ev && ev.code === 4001) { self._stop("unauthorized"); return; }
            // The session continued in another connection (this socket looked
            // dead to the server): reconnecting would take it straight back.
            if (ev && ev.code === 4002) { self._stop("replaced"); return; }
            // The document ended by itself. Reconnecting would start it again.
            if (ev && ev.code === 4003) { self._stop("ended"); return; }
            self.hydrated = false;
            self._setStatus("closed");
            if (!self._gotFrame) self._probeThenRetry();
            else self._scheduleRetry();
        };
        ws.onerror = function () {};
    };

    // Is anybody still there? A server that lost power or left the network closes
    // nothing, and the browser finds out after minutes: the page would go on
    // showing old values as current. So a quiet connection is asked (`ping`), and
    // one that does not answer is given up. Also asked while a write is unconfirmed:
    // the answer (`pong`) says that everything sent before it has arrived.
    App.prototype._keepWatch = function () {
        var self = this;
        clearTimeout(this._watch);
        this._watch = null;
        if (!this._idle || this.status !== "open") return;
        var quiet = Math.max(0, Date.now() - this._heardAt);
        this._watch = setTimeout(function () {
            if (Date.now() - self._heardAt < self._idle && !self._unconfirmed()) self._keepWatch();
            else self._ask(false);
        }, Math.max(self._idle - quiet, self._idle / 10));
    };

    App.prototype._ask = function (again) {
        var self = this, asked = Date.now();
        this._heard = false;
        for (var id in this.nodes)
            for (var name in this.nodes[id].own)
                this.nodes[id].asked[name] = !(name in this.nodes[id].pending);
        if (!this._send({ t: "ping" })) return;
        this._watch = setTimeout(function () {
            if (!self._answers) self._watch = null;           // it does not know the question
            else if (self._heard) self._keepWatch();
            // Much too late: this page was suspended, and the answer may be waiting.
            else if (!again && Date.now() - asked > 3 * self._answer) self._ask(true);
            else self._lost();
        }, this._answer);
    };

    App.prototype._unconfirmed = function () {
        for (var id in this.nodes) for (var name in this.nodes[id].own) return true;
        return false;
    };

    App.prototype._pong = function () {
        this._answers = true;
        this._keepWatch();
        for (var id in this.nodes) {
            var n = this.nodes[id];
            for (var name in n.asked)
                if (n.asked[name] && name in n.own) { n.values[name] = n.own[name]; delete n.own[name]; }
            n.asked = {};
        }
    };

    App.prototype._lost = function () {
        this._drop();
        this.hydrated = false;
        this._setStatus("closed");
        this._scheduleRetry();
    };

    App.prototype._drop = function () {
        var ws = this._ws;
        this._ws = null;
        clearTimeout(this._watch);
        this._watch = null;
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
        this._loggedOut().then(function (out) {
            if (self._stopped || self._ws) return;      // meanwhile opened again: an old answer
            if (out) self._stop("unauthorized");
            else self._scheduleRetry();
        });
    };

    // A login in front that has ended answers 401, or with its form, or sends the
    // request to another address. An XMLHttpRequest cannot tell the last one from a
    // server that is down; fetch() can.
    App.prototype._loggedOut = function () {
        var self = this;
        return this._http("GET", "/_qore/session").then(function (r) {
            if (r.status === 401 || !self._loginInFront) return r.status === 401;
            if (r.status) return (r.status === 200 || r.status === 403) && !(r.body && r.body.auth);
            if (!self._fetch) return false;
            return self._fetch.call(null, self.httpBase + "/_qore/session", { redirect: "manual" })
                .then(function (answer) { return answer.type === "opaqueredirect"; }, function () { return false; });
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
        return this._http("POST", "/_qore/logout").then(function (r) {
            // Only the server can expire the cookie: without its word, still logged in.
            if (r.status !== 200) {
                var err = new Error(r.status ? "logout failed (" + r.status + ")" : "the device cannot be reached");
                err.status = r.status;
                throw err;
            }
            self._save("");
            self._stop("unauthorized");
        });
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
        case "session":
            this._resumed = !!f.resumed && f.id === this._sid;
            this._save(f.id);
            return;
        case "schema": this._schema(f.schema || {}); return;
        case "env":    this._env(f); return;
        case "nav":    this._nav(f.href, f.replace); return;
        case "back":
            try { this.win.history.back(); } catch (e) {}
            return;
        case "reset":
            // A resumed session re-dumps the SAME document — same ids — so the
            // DOM is kept and patched (adopt-and-patch, §9.13a); anything else
            // is a different document and starts from nothing.
            if (this._adopt) this._unpool();       // a dump cut short by another drop
            this._focus = this._resumed ? this._focused() : null;
            if (this._resumed) this._pool(); else this._reset();
            return;
        case "ins":    this._ins(f); return;
        case "rm":     this._rm(f.id); return;
        case "mv":     this._mv(f); return;
        case "prop":   this._prop(f); return;
        case "listen":
            if (this.nodes[f.id]) this._listenTo(this.nodes[f.id], f.listen);
            return;
        case "focus":
            var fn = this.nodes[f.id];
            if (fn && fn.el.focus) fn.el.focus();
            return;
        case "modal":
            // §9.15a: showModal()/close() on a <dialog>. Guarded: a stale
            // frame for an unknown node or a non-dialog tag is dropped, and
            // the call itself can throw if the dialog is already in that
            // state — never fatal.
            var mn = this.nodes[f.id];
            if (!mn) return;
            try {
                if (f.show && typeof mn.el.showModal === "function")
                    mn.el.showModal();
                else if (!f.show && typeof mn.el.close === "function")
                    mn.el.close();
            } catch (e) {}
            return;
        case "push":   this._push(f); return;
        case "pong":   this._pong(); return;
        case "ready":
            this._delay = this._minDelay;
            this.hydrated = false;
            if (this._adopt) this._sweep();
            this._setStatus("open");
            this._syncSelects();
            this._catchUp();
            this._hookSchedule();
            if (this._resumed) this._hookResumed();
            this._resend();
            this._refocus(this._focus);
            this._focus = null;
            for (var src in this._failed) this._loadScripts([src]);
            if (this._idle) this._ask(false);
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
        Object.keys(this.nodes).forEach(function (id) {
            var n = self.nodes[id];
            self._cancelPending(n);
            self._hookDestroy(n);
            if (!n.page) return;
            // The root element stays: it must not keep the old page's handlers,
            // attributes and title.
            self._listenTo(n, []);
            for (var name in n.values) self._apply(n, name, defaultOf(n.spec.props[name]));
        });
        this.nodes = {};
        this._selects = {};
        var r = this.root;
        while (r.firstChild) r.removeChild(r.firstChild);
        r.className = "";
        r.removeAttribute("style");
        this._styled = {};
        this._lastStyled = 0;
        this._pageSheets = [];
        this._sheets();
    };

    // The namespace of a new node comes from its parent, not a table
    // (§9.19a): <svg> starts SVG, an SVG node's children are SVG, and
    // foreignObject's go back to HTML — so `Element { tag: "linearGradient" }`
    // inside an Svg works with no schema flag. SVG tags are case-sensitive.
    var SVG_NS = "http://www.w3.org/2000/svg";
    App.prototype._create = function (f) {
        var parent = this.nodes[f.parent], svg = f.tag === "svg"
            || (parent && !parent.page && parent.el.namespaceURI === SVG_NS && parent.tag !== "foreignObject");
        return svg && this.doc.createElementNS ? this.doc.createElementNS(SVG_NS, f.tag)
                                               : this.doc.createElement(f.tag);
    };
    function isSvg(el) { return el.namespaceURI === SVG_NS; }

    App.prototype._ins = function (f) {
        var old = this._adopt && this._adopt[f.id];
        if (old && old.tag === f.tag) { this._adoptNode(old, f); return; }
        var self = this;
        var isPage = f.tag === "page";
        var found = this._hydrating && this._hydrating[f.id];
        if (found && String(found.tagName).toLowerCase() !== f.tag.toLowerCase()) found = null;
        var el;
        try { el = isPage ? this.root : found || this._create(f); }
        catch (e) { complain("<" + f.tag + ">", e); return; }
        var node = { id: f.id, parent: f.parent, tag: f.tag, el: el, page: isPage,
                     spec: this._tags[f.tag] || this._tags[""], kids: [], text: null, html: [],
                     values: {},             // as the server knows them
                     own: {},                // … and what the user made of them since
                     asked: {},              // name -> true: `own` was sent before the last ping
                     css: {}, attrs: {}, epoch: {}, pending: {}, timers: {},
                     hook: null, listeners: {}, wired: false };
        if (this._hydrating && (found || isPage)) this._claim(node, f.props || {});
        for (var en in (f.epochs || {})) node.epoch[en] = f.epochs[en];
        this.nodes[f.id] = node;
        var props = f.props || {}, typed = found ? typedText(this, found) : null;
        for (var name in props) {
            if (name === "value" && typed !== null) node.values.value = props.value;
            else this._apply(node, name, props[name]);
        }
        if (typed !== null) node.own.value = typed;
        // Server markup the frame does not account for (a textarea's content,
        // a mismatch) goes; what it does was rebuilt by _apply("html").
        if (node.html.length && !("html" in props)) this._html(node, "");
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
        var prev = i > 0 && this.nodes[p.kids[i - 1]] ? this.nodes[p.kids[i - 1]].el : null;
        p.kids.splice(i, 0, node.id);
        // An adopted element already where it belongs is not touched: moving a
        // node blurs it, and resets a scrolled one.
        if (node.el.parentNode === p.el && this._prevKid(p, node.el) === prev) { this._optionsChanged(p); return; }
        if (!ref && this._adopt) ref = prev ? prev.nextSibling : this._firstAfterContent(p);   // stale siblings follow
        p.el.insertBefore(node.el, ref);
        this._hookMark(p);
        this._optionsChanged(p);
    };

    // A <select> shows the value it has only while an <option> with it exists, and
    // the browser picks another when that one goes. So whenever its options changed
    // the value is set again; one no option has shows blank, never as a choice
    // nobody made.
    App.prototype._optionsChanged = function (node) {
        while (node && (node.tag === "option" || node.tag === "optgroup")) node = this.nodes[node.parent];
        if (!node || node.tag !== "select") return;
        this._selects[node.id] = node;
        if (this.status === "open") this._syncSelects();        // in a dump: at its end
    };

    App.prototype._syncSelects = function () {
        var dirty = this._selects;
        this._selects = {};
        for (var id in dirty) {
            var n = dirty[id];
            if (this.nodes[id] !== n || !n.kids.length) continue;
            var v = this._current(n, "value");
            if (n.el.value !== v) n.el.value = v;
        }
    };

    // What an input-owned property holds: the user's last word, else the server's.
    App.prototype._current = function (node, name) {
        if (name in node.own) return node.own[name];
        var v = node.values[name];
        return v === undefined || v === null ? defaultOf(node.spec.props[name]) : v;
    };

    App.prototype._unplace = function (node) {
        var p = this.nodes[node.parent];
        if (p) { var i = p.kids.indexOf(node.id); if (i >= 0) p.kids.splice(i, 1); this._hookMark(p); }
        if (node.el.parentNode) node.el.parentNode.removeChild(node.el);
        this._optionsChanged(p);
    };

    App.prototype._rm = function (id) {
        var node = this.nodes[id];
        if (!node) return;
        this._unplace(node);
        var self = this;
        var restyle = false;
        (function drop(n) {
            self._cancelPending(n);
            self._hookDestroy(n);
            if (self._styled[n.id]) { delete self._styled[n.id]; restyle = true; }
            delete self.nodes[n.id];
            n.kids.forEach(function (k) { if (self.nodes[k]) drop(self.nodes[k]); });
        })(node);
        if (restyle) this._sheets();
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
        } else if (f.name in node.pending) {
            // Another viewer's edit, while this user is still at it: the later one
            // wins, and that is the one about to be sent.
            node.values[f.name] = f.value;
            return;
        }
        this._apply(node, f.name, f.value);
        this._hookMark(node);
    };

    // ------------------------------------------- server-side first paint --
    // The page arrived with the document already in #wui (§9.13b): every
    // element stamped with its node id (data-wid), and boot.state holding the
    // dump the server would have sent. Hydration replays that dump, taking
    // each element by its id instead of creating it — so the elements the
    // user sees (and may already have clicked into) are the ones the patcher
    // owns. Props are applied again from the frames, which makes the
    // server's HTML a first paint only: it never has to be exact. The socket
    // then RESUMES the session the page was rendered from, and adopt-and-patch
    // below reconciles whatever changed in between.

    App.prototype._hydrate = function (state) {
        var self = this, byId = {};
        (function walk(el) {
            for (var c = el.firstChild; c; c = c.nextSibling) {
                if (c.nodeType !== 1) continue;
                var w = c.getAttribute("data-wid");
                if (w !== null && w !== "") byId[w] = c;
                walk(c);
            }
        })(this.root);
        // The stylesheets the server put in <head> are this patcher's from now on.
        var head = this.doc.head;
        for (var c = head && head.firstChild; c; c = c.nextSibling) {
            if (c.nodeType === 1 && c.getAttribute("data-wui-sheet") !== null) {
                this._links[c.getAttribute("href")] = c;
                c.removeAttribute("data-wui-sheet");
            }
        }
        this._schema(state.schema || {});
        this._hydrating = byId;
        try {
            (state.nodes || []).forEach(function (f) {
                try { if (f && f.t === "ins") self._ins(f); } catch (e) { complain("<" + f.tag + ">", e); }
            });
        } finally {
            this._hydrating = null;
        }
        this._syncSelects();
        this._sheets();
        this.hydrated = true;
    };

    // A server-rendered element's content: its leading text node is the
    // node's `text`; anything else that is not a child element is server
    // markup, rebuilt (or dropped) by the patcher's own sanitizer.
    App.prototype._claim = function (node, props) {
        var el = node.el, first = el.firstChild;
        if (!node.page) el.removeAttribute("data-wid");     // the same DOM a client build makes
        if (!node.page && props.text && first && first.nodeType === 3) node.text = first;
        for (var c = el.firstChild; c; c = c.nextSibling) {
            if (c === node.text) continue;
            if (c.nodeType === 1 && c.getAttribute("data-wid") !== null) continue;
            node.html.push(c);
        }
    };

    // Text the user typed into a server-rendered field before this script ran, or
    // null. The field is compared with what the browser makes of the server's
    // attributes; a value restored by the browser itself (back, reload) does not
    // count, so without any key or click on the page nothing was typed.
    function typedText(app, el) {
        var tag = String(el.tagName).toLowerCase(), was = el.defaultValue;
        var ua = app.win && app.win.navigator && app.win.navigator.userActivation;
        if (was === undefined || (ua && !ua.hasBeenActive)) return null;
        if (tag === "textarea") {
            was = was.replace(/\r\n?/g, "\n");
        } else if (tag === "input" && ["checkbox", "radio", "range", "color"].indexOf(el.type) < 0) {
            var fresh = app.doc.createElement("input");
            fresh.type = el.type;
            fresh.value = was;
            was = fresh.value;
        } else {
            return null;
        }
        return el.value === was ? null : el.value;
    }

    // Reload-resume (§9.13b): a page request cannot carry sessionStorage, so on
    // the way out the tab leaves its id in a short cookie; the request that
    // reloads it renders the same session. `beforeunload`, because a browser
    // sends the next page's request BEFORE `pagehide` (Chrome does); `pagehide`
    // as well for one that skips the other. Cleared on a return from the
    // back/forward cache, where no request was made.
    App.prototype._keepAcrossReload = function () {
        var self = this, w = this.win;
        if (!w || !w.addEventListener || this._cookies === null) return;
        var leave = function () { if (self._sid) self._cookie("wui_resume", self._sid, 10); };
        w.addEventListener("beforeunload", leave);
        w.addEventListener("pagehide", leave);
        w.addEventListener("pageshow", function (e) {
            if (e && e.persisted) self._cookie("wui_resume", "", 0);
        });
    };

    App.prototype._cookie = function (name, value, maxAge) {
        if (this._cookies === null) return;
        var secure = this.win && this.win.location && this.win.location.protocol === "https:";
        try {
            this.doc.cookie = name + this._cookies + "=" + value + "; Path=/; Max-Age=" + maxAge +
                              "; SameSite=Strict" + (secure ? "; Secure" : "");
        } catch (e) {}
    };

    // ---------------------------------------------- resume: adopt-and-patch --
    // A resumed session's re-dump describes the document the DOM already
    // shows, by the same ids. The old nodes wait in a pool; each `ins` takes
    // its own back (same id, same tag) with its element, listeners, hook
    // instance and text node, and only what differs is applied. The element
    // is moved only when it is out of place — so focus, the caret, scroll
    // positions and mounted hooks survive a reconnect. What `ready` finds
    // still pooled is gone from the document and is removed.

    App.prototype._pool = function () {
        this._adopt = this.nodes;
        this.nodes = {};
        this._gen = (this._gen || 0) + 1;
        for (var id in this._adopt) this._cancelPending(this._adopt[id]);
    };

    App.prototype._unpool = function () {
        for (var id in this._adopt) if (!(id in this.nodes)) this.nodes[id] = this._adopt[id];
        this._adopt = null;
    };

    App.prototype._sweep = function () {
        var self = this, stale = this._adopt;
        this._adopt = null;
        Object.keys(stale).forEach(function (id) {
            if (self.nodes[id] === stale[id]) return;
            var n = stale[id];
            self._cancelPending(n);
            self._hookDestroy(n);
            delete self._styled[id];
            if (n.el.parentNode && n.el !== self.root) n.el.parentNode.removeChild(n.el);
        });
        this._sheets();
    };

    // The element sibling before `el` that is one of p's current children
    // (skipping text, `html` markup and not-yet-swept stale nodes).
    App.prototype._prevKid = function (p, el) {
        for (var s = el.previousSibling; s; s = s.previousSibling) {
            for (var i = 0; i < p.kids.length; i++) {
                var k = this.nodes[p.kids[i]];
                if (k && k.el === s) return s;
            }
        }
        return null;
    };

    // The first child of p's element after its own `text` node and `html`
    // markup — where its first child element goes.
    App.prototype._firstAfterContent = function (p) {
        var c = p.el.childNodes;
        for (var i = 0; i < c.length; i++)
            if (c[i] !== p.text && p.html.indexOf(c[i]) < 0) return c[i];
        return null;
    };

    function defaultOf(spec) {
        if (spec["default"] !== undefined) return spec["default"];
        switch (spec.type) {
        case "string": return "";
        case "bool":   return false;
        case "int": case "real": return 0;
        case "enum":   return spec.values && spec.values.length ? String(spec.values[0]).toLowerCase() : "";
        case "list":   return [];
        case "map":    return {};
        default:       return null;
        }
    }
    function same(a, b) { return a === b || JSON.stringify(a) === JSON.stringify(b); }

    App.prototype._adoptNode = function (node, f) {
        var self = this, props = f.props || {}, epochs = f.epochs || {};
        delete this._adopt[f.id];
        this.nodes[f.id] = node;
        node.kids = [];
        node.gen = this._gen;
        var changed = false;
        Object.keys(node.spec.props).forEach(function (name) {
            var spec = node.spec.props[name];
            var next = name in props ? props[name] : defaultOf(spec);
            var known = name in node.values ? node.values[name] : defaultOf(spec);
            var serverWrote = (epochs[name] || 0) > (node.epoch[name] || 0);
            if (name in epochs) node.epoch[name] = epochs[name];
            if (spec.owned && !serverWrote && name in node.own) {
                node.values[name] = next;       // the draft stays; _resend sends it again
                return;
            }
            if (same(next, known) && !(name in node.own)) return;
            self._apply(node, name, next);
            changed = true;
        });
        this._listenTo(node, f.listen);
        if (changed) this._hookMark(node);
        if (!node.page) this._place(node, f.parent, f.index);
    };

    // ------------------------------------------------------------ apply --

    // A value the browser refuses (an attribute name with a space, a `Meter` value
    // that is no number) costs that one property, not the page.
    App.prototype._apply = function (node, name, value) {
        var spec = node.spec.props[name];
        if (!spec) return;
        node.values[name] = value;
        if (spec.owned) delete node.own[name];
        try { this._show(node, name, value, spec); }
        catch (e) { complain("<" + node.tag + "> " + name, e); }
        // The browser fits a value into min, max, step and type as they are at that
        // moment, and an <option> counts by the value it has.
        if (node.tag === "input" && /^(min|max|step|type)$/.test(name) && node.values.value !== undefined) {
            var v = this._current(node, "value");
            if (node.el.value !== v) node.el.value = v;
        } else if (node.tag === "option") {
            this._optionsChanged(node);
        }
    };

    App.prototype._show = function (node, name, value, spec) {
        var el = node.el;
        if (node.page) {
            if (name === "title") { this.doc.title = value || ""; return; }
            if (name === "stylesheets") { this._pageSheets = value || []; this._sheets(); return; }
            if (name === "scripts") { this._loadScripts(value || []); return; }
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
        case "html":
            if (isSvg(el)) {
                if (value && !node.svgHtmlWarned && typeof console !== "undefined") {
                    node.svgHtmlWarned = true;
                    console.warn("Wui: `html` on an SVG element is ignored (the sanitizer is HTML) — <" + node.tag + ">");
                }
                return;
            }
            this._html(node, value);
            return;
        case "hook":
            this._setHook(node, value);
            return;
        case "styles":
            // One more element with sheets that are there already changes nothing: a
            // later id never moves a sheet forward.
            var known = !this._styled[node.id] && node.id > this._lastStyled && (value || []).every(function (h) {
                return this._elementSheets[h] === true;
            }, this);
            if (value && value.length) this._styled[node.id] = true;
            else delete this._styled[node.id];
            this._lastStyled = Math.max(this._lastStyled, node.id);
            if (!known) this._sheets();
            return;
        case "scripts":
            // Unlike `styles`: a script cannot be unloaded, so naming one is
            // enough — load it, keep it, no bookkeeping (§9.14).
            this._loadScripts(value || []);
            return;
        case "class":
            // SVG's className is a read-only SVGAnimatedString.
            if (isSvg(el)) setAttr(el, "class", (value || []).join(" "));
            else el.className = (value || []).join(" ");
            return;
        case "visible":
            this._display(node);
            return;
        case "css":
            var next = value || {}, prev = node.css, k;
            for (k in prev) if (!(k in next)) setStyle(el, k, "");
            for (k in next) setStyle(el, k, next[k]);
            node.css = next;
            this._display(node);
            return;
        case "attrs":
            var na = value || {}, pa = node.attrs, a;
            for (a in pa) if (!(a in na)) el.removeAttribute(a);
            node.attrs = na;
            for (a in na) {
                try { setAttr(el, a, na[a]); } catch (e) { complain("<" + node.tag + "> attrs", e); }
            }
            return;
        case "attr":
            setAttr(el, spec.attrName || name.toLowerCase(), value, spec.type === "var");
            return;
        case "prop":
            if (value === null || value === undefined) el.removeAttribute(name.toLowerCase());
            else el[name] = value;
            return;
        }
    };

    // A `var` prop keeps "" as a value (Option { value: "" } is value="", not
    // "submit the text" — §9.17); only null/undefined remove it.
    function setAttr(el, name, value, keepEmpty) {
        if (value === null || value === undefined || value === false || (value === "" && !keepEmpty))
            el.removeAttribute(name);
        else
            el.setAttribute(name, value === true ? "" : String(value));
    }

    // `el.style["--accent"] = …` does nothing: a custom property has its own setter.
    function setStyle(el, name, value) {
        if (name.indexOf("--") === 0 && el.style.setProperty) el.style.setProperty(name, value === null || value === undefined ? "" : String(value));
        else el.style[name] = value;
    }

    // `visible: false` is an inline display:none, never the [hidden] attribute
    // (§9.4a): an author rule like `.footer { display: flex }` beats [hidden].
    App.prototype._display = function (node) {
        var hidden = node.values.visible === false;
        node.el.style.display = hidden ? "none" : (node.css.display || "");
    };

    // The <head>'s stylesheets: every live element's `styles` (a component's
    // own CSS — e.g. a module's, served from /_qore/mod/), first use first,
    // THEN Page.stylesheets, so the app's rules win on equal specificity.
    // Reconciled by href: a sheet that stays is never removed and re-added
    // (that would flash the page unstyled), only re-ordered when it must be.
    App.prototype._sheets = function () {
        if (this._hydrating) return;           // once, at the end: the server's order is final
        var self = this, head = this.doc.head || this.root, want = [], seen = {};
        var add = function (h) { h = String(h); if (h && !seen[h]) { seen[h] = 1; want.push(h); } };
        Object.keys(this._styled).map(Number).sort(function (a, b) { return a - b; })
            .forEach(function (id) {
                var n = self.nodes[id] || (self._adopt && self._adopt[id]);
                ((n && n.values.styles) || []).forEach(add);
            });
        this._elementSheets = {};
        want.forEach(function (h) { self._elementSheets[h] = true; });
        this._pageSheets.forEach(add);
        Object.keys(this._links).forEach(function (h) {
            if (seen[h]) return;
            var l = self._links[h];
            if (l.parentNode) l.parentNode.removeChild(l);
            delete self._links[h];
        });
        var prev = null;
        want.forEach(function (h) {
            var l = self._links[h];
            if (!l) {
                l = self._links[h] = self.doc.createElement("link");
                l.setAttribute("rel", "stylesheet");
                l.setAttribute("href", self._asset(h));
            }
            // In order already (right after the previous wanted one)? Leave it.
            var ok = l.parentNode === head && (prev ? l.previousSibling === prev : true);
            if (!ok) head.insertBefore(l, prev ? prev.nextSibling : self._firstSheetSlot(head));
            prev = l;
        });
    };

    // Where the first stylesheet goes: before any <link> we own, else at the
    // end of <head>.
    App.prototype._firstSheetSlot = function (head) {
        for (var c = head.firstChild; c; c = c.nextSibling)
            for (var h in this._links) if (this._links[h] === c) return c;
        return null;
    };

    // One that fails to load is asked for again: a few times by itself, then with
    // each reconnect.
    App.prototype._loadScripts = function (list) {
        var self = this, head = this.doc.head || this.root;
        list.forEach(function (src) {
            if (self._scripts[src]) return;
            self._scripts[src] = true;
            var sc = self.doc.createElement("script");
            sc.setAttribute("src", self._asset(src));
            sc.addEventListener("load", function () { delete self._failed[src]; });
            sc.addEventListener("error", function () {
                if (sc.parentNode) sc.parentNode.removeChild(sc);
                delete self._scripts[src];
                var n = self._failed[src] = (self._failed[src] || 0) + 1;
                if (n <= 3) setTimeout(function () {
                    if (self._failed[src]) self._loadScripts([src]);
                }, self._maxDelay * n);
            });
            head.appendChild(sc);
        });
    };

    // ------------------------------------------------------------- hooks --
    // One instance per hooked node: Object.create(definition), with `el` and
    // `emit`. A node whose hook is not registered yet waits (its script may
    // still be loading); Wui.hook() mounts it then.

    function callHook(inst, fn, args) {
        if (!inst || typeof inst[fn] !== "function") return;
        try { inst[fn].apply(inst, args || []); }
        catch (e) { if (typeof console !== "undefined") console.error("Wui hook " + fn + ":", e); }
    }

    App.prototype._setHook = function (node, name) {
        name = name ? String(name) : "";
        if (node.hook && node.hook.name === name) return;
        this._hookDestroy(node);
        if (!name) return;
        node.hook = { name: name, inst: null, queue: [] };
        this._hookMark(node);
    };

    App.prototype._hookMark = function (node) {
        if (!node || !node.hook) return;
        this._hookDirty[node.id] = true;
        this._hookSchedule();
    };

    App.prototype._hookSchedule = function () {
        // During a dump the frames keep coming: "ready" schedules the flush.
        if (this._hookTimer || this.status !== "open" || !Object.keys(this._hookDirty).length) return;
        var self = this, win = this.win;
        var run = this._hookTimer = function () {
            if (self._hookTimer !== run) return;
            self._hookTimer = null;
            self._hookFlush();
        };
        // No animation frame ever comes in a hidden page, and a notification or an
        // alarm is meant for just that one.
        if (win && win.requestAnimationFrame && !this._hidden()) win.requestAnimationFrame(run);
        else setTimeout(run, 0);
    };

    App.prototype._hidden = function () { return this.doc.visibilityState === "hidden"; };

    App.prototype._hookFlush = function () {
        var dirty = this._hookDirty;
        this._hookDirty = {};
        for (var id in dirty) {
            var node = this.nodes[id];
            if (node && node.hook) this._hookRun(node);
        }
    };

    // Mount (when the definition exists), else update; then hand over what
    // was pushed while the mount was pending.
    App.prototype._hookRun = function (node) {
        var h = node.hook, self = this;
        if (!h.inst) {
            var def = HOOKS[h.name];
            if (!def) return;
            h.inst = Object.create(def);
            h.inst.el = node.el;
            h.inst.emit = function (name, data) {
                if (self.status !== "open" || self.nodes[node.id] !== node) return false;
                self._flushAll();
                return self._send({ t: "hook", id: node.id, name: String(name),
                                    data: data === undefined ? null : data });
            };
            callHook(h.inst, "mounted");
        } else {
            callHook(h.inst, "updated");
        }
        var q = h.queue;
        h.queue = [];
        q.forEach(function (p) { callHook(h.inst, "received", [p.name, p.data]); });
    };

    App.prototype._hookResumed = function () {
        for (var id in this.nodes) {
            var h = this.nodes[id].hook;
            if (h && h.inst) callHook(h.inst, "resumed");
        }
    };

    App.prototype._hookDestroy = function (node) {
        var h = node.hook;
        if (!h) return;
        node.hook = null;
        delete this._hookDirty[node.id];
        if (h.inst) callHook(h.inst, "destroyed");
    };

    App.prototype._push = function (f) {
        var node = this.nodes[f.id];
        if (!node || !node.hook) return;
        var h = node.hook;
        if (h.inst && !this._hookDirty[node.id]) {
            callHook(h.inst, "received", [f.name, f.data]);
            return;
        }
        if (h.queue.length < MAX_QUEUED_PUSHES) h.queue.push({ name: f.name, data: f.data });
    };

    function registerHook(name, def) {
        HOOKS[String(name)] = def;
        APPS.forEach(function (app) {
            for (var id in app.nodes) {
                var n = app.nodes[id];
                if (n.hook && n.hook.name === String(name) && !n.hook.inst) app._hookMark(n);
            }
        });
    }

    // ------------------------------------------------------- input-owned --
    // The browser is authoritative for an owned value while the user edits
    // (§9.1a): text goes up debounced, a checkbox/select change at once, each
    // tagged with the last epoch this client saw. Server echoes never arrive
    // (provenance), so an incoming value is always deliberate and applies even
    // to a focused input.

    // What the user did last is kept in `node.own` until the server is known to have
    // it (`pong`) or writes the property itself.

    App.prototype._wireOwned = function (node) {
        var self = this, el = node.el, props = node.spec.props;
        if (node.wired) return;
        node.wired = true;
        if (props.value && props.value.owned) {
            var immediate = node.tag === "select";
            el.addEventListener(immediate ? "change" : "input", function () {
                if (el.type === "checkbox" || el.type === "radio") return;   // `checked` is theirs
                self._queueSet(node, "value", el.value, immediate ? 0 : self._debounce);
            });
        }
        if (props.checked && props.checked.owned)
            el.addEventListener("change", function () { self._tick(node); });
        // <details>: a toggle the server caused is not echoed back.
        if (props.open && props.open.owned) {
            el.addEventListener("toggle", function () {
                if (!!el.open !== !!self._current(node, "open")) self._queueSet(node, "open", !!el.open, 0);
            });
        }
    };

    // A checkbox or radio button as the user left it. For the radio button that this
    // turned off the browser has no event: it is reported here, and first.
    App.prototype._tick = function (node) {
        var on = !!node.el.checked;
        if (on === !!this._current(node, "checked")) return;
        if (on && node.el.type === "radio") {
            for (var id in this.nodes) {
                var n = this.nodes[id];
                if (n !== node && n.el.type === "radio" && n.tag === "input" && !n.el.checked && this._current(n, "checked"))
                    this._queueSet(n, "checked", false, 0);
            }
        }
        this._queueSet(node, "checked", on, 0);
    };

    App.prototype._queueSet = function (node, name, value, delay) {
        var self = this;
        (this._dirty || (this._dirty = {}))[node.id] = node;
        node.own[name] = value;
        delete node.asked[name];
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

    // Every pending write-back, on every node. An event (or a hook emit)
    // calls this first: the user's edits happened BEFORE the click, so they
    // must reach the document before it — a form's submit button must not see
    // the field it was typed into a debounce interval late.
    App.prototype._flushAll = function () {
        var dirty = this._dirty || {}, self = this;
        this._dirty = {};
        Object.keys(dirty).forEach(function (id) {
            var n = dirty[id];
            if (self.nodes[id] !== n) return;                // gone since
            Object.keys(n.pending).forEach(function (name) { self._flush(n, name); });
        });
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
        open:      function (el) { return !!el.open; },
        key:       function (el, e) { return String(e.key || ""); },
        modifiers: function (el, e) {
            return (e.shiftKey ? 1 : 0) | (e.ctrlKey ? 2 : 0) | (e.altKey ? 4 : 0) | (e.metaKey ? 8 : 0);
        }
    };
    // Default actions the server cannot decide in time (§9.5a rule 5): a
    // handled click, submit or key is the document's, not the browser's. A click
    // only as far as it is the element's own: a checkbox, link or button inside a
    // clickable row still works, and ticking is what a checkbox is for.
    var CONTROLS = { a: 1, button: 1, input: 1, select: 1, textarea: 1, label: 1, summary: 1, option: 1 };

    function tagOf(el) { return String(el.tagName || "").toLowerCase(); }
    function isTick(el) { return tagOf(el) === "input" && (el.type === "checkbox" || el.type === "radio"); }

    // The control within `el` that this click is for, if any.
    function innerControl(el, e) {
        for (var t = e.target; t && t !== el; t = t.parentNode) if (CONTROLS[tagOf(t)]) return t;
        return null;
    }

    App.prototype._listen = function (node, name) {
        var self = this, ev = node.spec.events[name];
        if (!ev || node.listeners[name]) return;
        var fn = node.listeners[name] = function (e) {
            if (ev.key && e.key !== ev.key) return;
            // Keys that go to an input method (the Enter that picks a word) are its own.
            if (ev.dom === "keydown" && (e.isComposing || e.keyCode === 229)) return;
            var inner = ev.dom === "click" ? innerControl(node.el, e) : null;
            if ((ev.dom === "submit" || ev.key || (ev.dom === "click" && !inner && !isTick(node.el))) && e.preventDefault)
                e.preventDefault();
            // A click on a label comes again as one on its control.
            if (inner && inner.control && !inner.control.disabled && inner.control !== e.target
                && node.el.contains(inner.control)) return;
            if (self.status !== "open") return;        // the veil drops input (§9.13a)
            // The tick is there already, its `change` comes after this event.
            if (ev.dom === "click" && e.target && isTick(e.target)) self._ticked(e.target);
            // The value an event carries and the property write-backs must not
            // race: flush the pending writes first — this node's AND every
            // other's (a Save button after typing in a field).
            self._flushAll();
            var args = (ev.args || []).map(function (a) {
                var x = EXTRACT[a[0]];
                return x ? x(node.el, e) : null;
            });
            self._send({ t: "ev", id: node.id, name: name, args: args });
        };
        node.el.addEventListener(ev.dom, fn);
    };

    App.prototype._ticked = function (el) {
        var self = this;
        for (var id in this.nodes) {
            if (this.nodes[id].el !== el) continue;
            var node = this.nodes[id];
            this._tick(node);
            // Taken back when somebody else cancels the click.
            setTimeout(function () { if (self.nodes[node.id] === node) self._tick(node); }, 0);
            return;
        }
    };

    // Exactly these.
    App.prototype._listenTo = function (node, names) {
        var self = this, want = {};
        (names || []).forEach(function (ev) { want[ev] = true; self._listen(node, ev); });
        Object.keys(node.listeners).forEach(function (ev) { if (!want[ev]) self._unlisten(node, ev); });
    };

    App.prototype._unlisten = function (node, name) {
        var fn = node.listeners[name], ev = node.spec.events[name];
        delete node.listeners[name];
        if (fn && ev && node.el.removeEventListener) node.el.removeEventListener(ev.dom, fn);
    };

    // ------------------------------------------- resume: form recovery --
    // A resumed session re-dumps the whole tree (same ids, same epochs), and the
    // DOM is adopted in place (above). What the user typed and the server does not
    // have, also while the dump came in, is sent again. It loses to a server write
    // the browser missed: the re-dump carries a higher epoch (§9.13a item 4). Only
    // what the user did counts, never a difference between the field and the
    // document: a browser shows many values its own way (37 on a slider with step
    // 10), and that is nobody's edit.

    App.prototype._resend = function () {
        for (var id in this.nodes) {
            var n = this.nodes[id];
            for (var name in n.own) {
                this._cancelPending(n, name);
                var known = n.values[name];
                if (same(n.own[name], known === undefined ? defaultOf(n.spec.props[name]) : known)) delete n.own[name];
                else this._queueSet(n, name, n.own[name], 0);
            }
        }
    };

    // An element that had to be moved lost the focus.
    App.prototype._focused = function () {
        var el = this.doc.activeElement, f = null;
        for (var id in this.nodes) if (el && this.nodes[id].el === el) f = { el: el };
        if (f) try { f.start = el.selectionStart; f.end = el.selectionEnd; } catch (e) {}
        return f;
    };

    App.prototype._refocus = function (f) {
        var now = this.doc.activeElement;
        if (!f || now === f.el || (now && now !== this.doc.body) || !this.root.contains(f.el)) return;
        f.el.focus();
        if (f.start !== undefined && f.start !== null && f.el.setSelectionRange) {
            try { f.el.setSelectionRange(f.start, f.end); } catch (e) {}
        }
    };

    // ------------------------------------------------- Router + Viewport --
    // `env` (before the dump) says whether the page has a Router (and in which
    // mode) and the Viewport's media queries; the answer carries the location
    // and the first matching query, so the first paint is already right.
    // Later the location relays on popstate/hashchange/an intercepted link,
    // and a breakpoint on a crossing — never on every resize step.

    App.prototype._href = function () {
        var l = this.win && this.win.location;
        return l ? (l.pathname || "/") + (l.search || "") + (l.hash || "") : "/";
    };

    App.prototype._env = function (f) {
        if ("route" in f) this._route = f.route || null;
        if (f.media) this._watchMedia(f.media);
        if (this.status === "open") {          // media reassigned mid-session
            this._bp = this._mediaIndex();
            this._rememberBp();
            this._send({ t: "bp", index: this._bp });
            return;
        }
        var reply = { t: "env" };
        if (this._route) { reply.loc = this._told = this._href(); this._rememberLoc(); }
        if (f.media) { reply.bp = this._bp = this._mediaIndex(); this._rememberBp(); }
        this._sendRaw(reply);
    };

    // Before `ready` the status is not "open" — the env reply must still go.
    App.prototype._sendRaw = function (frame) {
        if (!this._ws) return false;
        try { this._ws.send(JSON.stringify(frame)); return true; } catch (e) { return false; }
    };

    App.prototype._nav = function (href, replace) {
        var h = this.win && this.win.history;
        if (!h || typeof href !== "string") return;
        try { if (replace) h.replaceState(null, "", href); else h.pushState(null, "", href); } catch (e) {}
        this._told = this._href();
        this._rememberLoc();
    };

    App.prototype._tellLoc = function () {
        if (this._route && this._send({ t: "loc", href: this._href() })) this._told = this._href();
        this._rememberLoc();
    };

    App.prototype._tellBp = function () {
        var i = this._mediaIndex();
        if (i === this._bp || this.status !== "open") return;
        this._bp = i;
        this._rememberBp();
        this._send({ t: "bp", index: i });
    };

    // A link followed or a breakpoint crossed between `env` and `ready`.
    App.prototype._catchUp = function () {
        if (this._route && this._href() !== this._told) this._tellLoc();
        if (this._mql.length) this._tellBp();
    };

    App.prototype._listenLocation = function () {
        var self = this, w = this.win;
        if (!w || !w.addEventListener) return;
        var relay = function () { self._tellLoc(); };
        w.addEventListener("popstate", relay);
        w.addEventListener("hashchange", relay);
        // Path mode: a plain same-origin link would reload the page (and end the
        // session) — it becomes a history entry instead. A handled click was
        // already taken by the document (preventDefault in _listen).
        this.root.addEventListener("click", function (e) {
            if (self._route !== "path" || e.defaultPrevented) return;
            if (e.button || e.ctrlKey || e.metaKey || e.shiftKey || e.altKey) return;
            var a = e.target;
            while (a && a !== self.root && !(a.tagName && a.tagName.toUpperCase() === "A")) a = a.parentNode;
            if (!a || a === self.root || !a.getAttribute) return;
            var href = a.getAttribute("href");
            if (!href || href.charAt(0) !== "/" || href.charAt(1) === "/") return;
            if (a.getAttribute("target") || a.getAttribute("download") !== null) return;
            if (e.preventDefault) e.preventDefault();
            self._nav(href, false);
            relay();
        });
    };

    App.prototype._watchMedia = function (queries) {
        var self = this, mm = this.win && this.win.matchMedia;
        this._mql.forEach(function (l) { if (l.removeEventListener) l.removeEventListener("change", self._onMedia); });
        this._mql = [];
        if (!mm) return;
        this._mql = queries.map(function (q) {
            var l;
            try { l = mm.call(self.win, q); } catch (e) { l = { matches: false }; }
            if (l.addEventListener) l.addEventListener("change", self._onMedia);
            else if (l.addListener) l.addListener(self._onMedia);
            return l;
        });
    };

    // The breakpoint, for the next page request to render at (§9.13b).
    App.prototype._rememberBp = function () { this._cookie("wui_bp", String(this._bp), 31536000); };

    // The location, same purpose: a hash-mode fragment never reaches the GET,
    // so the tab leaves its href behind for the next render to apply (§9.13b
    // "guesses; the browser corrects"). Path mode needs nothing — the request
    // itself carries the path.
    App.prototype._rememberLoc = function () {
        if (this._route === "hash")
            this._cookie("wui_loc", encodeURIComponent(this._href()), 31536000);
    };

    App.prototype._mediaIndex = function () {
        for (var i = 0; i < this._mql.length; i++) if (this._mql[i].matches) return i;
        return -1;
    };

    // ------------------------------------------------------------- html --
    // `html` (§9.2): inline markup, sanitized HERE by an allow-list tokenizer
    // that builds nodes with createElement — never innerHTML, so nothing the
    // string says can run. Allowed: inline formatting tags, `a href` with an
    // http(s)/mailto/tel/relative target, and class/title/lang/dir. A
    // script/style/… element is dropped with its content; any other unknown
    // tag is dropped and its text kept. Rendered after `text` and before the
    // element's children.

    var INLINE = { a: 1, abbr: 1, b: 1, br: 1, cite: 1, code: 1, del: 1, em: 1, i: 1, ins: 1,
                   kbd: 1, mark: 1, q: 1, s: 1, small: 1, span: 1, strong: 1, sub: 1, sup: 1,
                   u: 1, wbr: 1 };
    var VOID = { br: 1, wbr: 1 };
    var DROP = { script: 1, style: 1, template: 1, iframe: 1, object: 1, embed: 1, svg: 1,
                 math: 1, textarea: 1, title: 1, noscript: 1, select: 1 };
    var ATTRS = { "class": 1, title: 1, lang: 1, dir: 1 };
    var ENT = { amp: "&", lt: "<", gt: ">", quot: "\"", apos: "'", nbsp: " " };

    function decode(t) {
        return t.replace(/&(#x[0-9a-f]+|#[0-9]+|[a-z]+);/gi, function (m, e) {
            if (e.charAt(0) === "#") {
                var c = e.charAt(1) === "x" || e.charAt(1) === "X" ? parseInt(e.slice(2), 16) : parseInt(e.slice(1), 10);
                return c > 0 && c < 0x110000 ? String.fromCodePoint(c) : m;
            }
            var k = e.toLowerCase();
            return ENT.hasOwnProperty(k) ? ENT[k] : m;
        });
    }
    function safeHref(h) {
        var t = h.replace(/[\u0000- \u007f]/g, "");
        var m = /^([a-z][a-z0-9+.-]*):/i.exec(t);
        return !m || /^(https?|mailto|tel)$/i.test(m[1]);
    }

    function isSpace(c) { return c === " " || (c >= "\t" && c <= "\r"); }
    function isLetter(c) { return (c >= "a" && c <= "z") || (c >= "A" && c <= "Z"); }

    // Reads the tags of one text: `</name attr attr=v attr="v" attr='v' />`; a `<`
    // that starts no such thing is text. The twin of TagReader in
    // lib/wui/wui-html.cpp, and like it by hand: a regular expression looks at the
    // whole rest of the text again for each `<` of `<a <a <a …`.
    function tagReader(html) {
        var text = {};            // each `<` known to start no tag
        var unquoted;             // each `<` the current scan went over, outside of quotes

        // A run without quotes, spaces and `>` — nor `/` and `=`, in a name.
        function word(i, name) {
            var from = i;
            for (; i < html.length; i++) {
                var c = html.charAt(i);
                if (isSpace(c) || c === '"' || c === "'" || c === ">" || (name && (c === "/" || c === "="))) break;
                // Not `</`: its slash ends a name here, but starts an end tag there.
                if (c === "<" && !(name && html.charAt(i + 1) === "/")) unquoted.push(i);
            }
            return html.slice(from, i);
        }
        function spaces(i) { while (isSpace(html.charAt(i))) i++; return i; }

        function scan(i) {
            var closing = html.charAt(i) === "/", from = closing ? ++i : i;
            if (!isLetter(html.charAt(i))) return null;
            for (var c = html.charAt(i); isLetter(c) || c === "-" || (c >= "0" && c <= "9"); c = html.charAt(i)) i++;
            var tag = { name: html.slice(from, i).toLowerCase(), closing: closing, attrs: [], end: 0 };
            for (;;) {
                var spaced = isSpace(html.charAt(i));
                i = spaces(i);
                if (html.charAt(i) === "/" && html.charAt(i + 1) === ">") { tag.end = i + 2; return tag; }
                if (html.charAt(i) === ">") { tag.end = i + 1; return tag; }
                var name = spaced ? word(i, true) : "";
                if (!name) return null;
                i += name.length;
                var value = "", v = spaces(i);
                if (html.charAt(v) === "=") {
                    v = spaces(v + 1);
                    var quote = html.charAt(v);
                    if (quote === '"' || quote === "'") {
                        var close = html.indexOf(quote, v + 1);
                        if (close < 0) return null;
                        value = html.slice(v + 1, close);
                        i = close + 1;
                    } else {
                        value = word(v, false);
                        if (!value) return null;
                        i = v + value.length;
                    }
                }
                tag.attrs.push([name, value]);
            }
        }

        // The tag that starts at `at` (a `<`), or null.
        return function (at) {
            if (text[at]) return null;
            unquoted = [];
            var tag = scan(at + 1);
            // What stopped this one also stops a tag that would start within it,
            // outside of quotes: it goes through the same characters.
            if (!tag) unquoted.forEach(function (i) { text[i] = true; });
            return tag;
        };
    }

    // Where the first `</name >` at or after `from` ends, or the end of the text.
    function afterEndTag(html, name, from) {
        var re = new RegExp("</" + name + "[ \\t-\\r]*>", "ig");
        re.lastIndex = from;
        return re.exec(html) ? re.lastIndex : html.length;
    }

    function sanitize(doc, html) {
        var out = [], stack = [], open = {}, read = tagReader(html), pos = 0;
        var add = function (n) {
            if (stack.length) stack[stack.length - 1].el.appendChild(n); else out.push(n);
        };
        while (pos < html.length) {
            if (html.charAt(pos) !== "<") {
                var next = html.indexOf("<", pos);
                if (next < 0) next = html.length;
                add(doc.createTextNode(decode(html.slice(pos, next))));
                pos = next;
                continue;
            }
            if (html.substr(pos, 4) === "<!--") {
                var end = html.indexOf("-->", pos + 4);
                pos = end < 0 ? html.length : end + 3;
                continue;
            }
            var tag = read(pos);
            if (!tag) { add(doc.createTextNode("<")); pos++; continue; }
            pos = tag.end;
            if (DROP.hasOwnProperty(tag.name)) {
                if (!tag.closing) pos = afterEndTag(html, tag.name, pos);
                continue;
            }
            if (!INLINE.hasOwnProperty(tag.name)) continue;
            if (tag.closing) {
                if (open[tag.name]) {
                    do { var top = stack.pop(); open[top.name]--; } while (top.name !== tag.name);
                }
                continue;
            }
            var el = doc.createElement(tag.name);
            tag.attrs.forEach(function (a) {
                var name = a[0].toLowerCase(), link = name === "href" && tag.name === "a";
                if (!link && !ATTRS.hasOwnProperty(name)) return;
                var val = decode(a[1]);
                if (!link || safeHref(val)) el.setAttribute(name, val);
            });
            add(el);
            if (!VOID[tag.name]) {
                stack.push({ name: tag.name, el: el });
                open[tag.name] = (open[tag.name] || 0) + 1;
            }
        }
        return out;
    }

    App.prototype._html = function (node, value) {
        var el = node.el;
        node.html.forEach(function (n) { if (n.parentNode === el) el.removeChild(n); });
        node.html = value ? sanitize(this.doc, String(value)) : [];
        var first = node.kids.length && this.nodes[node.kids[0]] ? this.nodes[node.kids[0]].el : null;
        // Hydrating: the children are the server's, not claimed yet.
        for (var c = this._hydrating && !first ? el.firstChild : null; c; c = c.nextSibling)
            if (c.nodeType === 1 && c.getAttribute("data-wid") !== null) { first = c; break; }
        // Adopting: they are there, but not placed yet.
        if (!first && this._adopt) first = node.text ? node.text.nextSibling : el.firstChild;
        node.html.forEach(function (n) { el.insertBefore(n, first); });
    };

    var Wui = {
        App: App,
        sanitize: sanitize,
        hook: registerHook,
        connect: function (opts) { return new App(opts).open(); }
    };
    if (typeof module !== "undefined" && module.exports) module.exports = Wui;
    else root.Wui = Wui;
})(typeof window !== "undefined" ? window : this);
