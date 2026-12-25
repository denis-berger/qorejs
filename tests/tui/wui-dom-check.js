// requires: httpserver
// The Wui browser patcher (lib/web/wui.js) driven INSIDE qorejs against a
// minimal fake DOM — plans/020-wui.md §11.4 tier 1. The patcher is the real file a
// browser loads from /_qore/wui.js; only `document` and `WebSocket` are
// stand-ins. Driven by test-wui-rung1.sh, which owns the --serve-web server.
//
//   qorejs wui-dom-check.js dom <host:port>       the patcher end to end
//   qorejs wui-dom-check.js hostile <host:port>   raw frames vs the §9.9b whitelist
//   qorejs wui-dom-check.js list <host:port>      the keyed Repeater (fixtures/wui-list.qml)
//   qorejs wui-dom-check.js todo <host:port>      TodoMVC (examples/wui/todo.qml), incl. the
//                                                 §6.5 acceptance test: an edit in progress
//                                                 survives other rows' toggle/remove
//   qorejs wui-dom-check.js route|path <host:port>  Router/Route/Viewport, hash and path
//                                                 mode (fixtures/wui-route{,-path}.qml)
//   qorejs wui-dom-check.js resume <host:port>    a tab reconnecting within the grace
//                                                 period: same document, drafts back
//   qorejs wui-dom-check.js grace <host:port>     … after it (QOREJS_WEB_GRACE=1): fresh
//   qorejs wui-dom-check.js broadcast <host:port> two viewers of a --broadcast document
//   qorejs wui-dom-check.js hold <host:port>      connect, click twice, print the session
//                                                 id, then sit (the runner SIGSTOPs it)
//   qorejs wui-dom-check.js takeover <host:port> <id>
//                                                 resume that id while its socket is
//                                                 silent: the newcomer takes over
//   qorejs wui-dom-check.js claim <host:port> <id>
//                                                 connect, resuming a page-rendered session
//   qorejs wui-dom-check.js dashboard <host:port> examples/wui/dashboard.qml end to end
//   qorejs wui-dom-check.js cli <host:port>      CliWeb read path (fixtures/cli-web.qml):
//                                                 deep link, nav, table, bool tint, help,
//                                                 push, and the poll-storm zero-frame check
//   qorejs wui-dom-check.js cli-write <host:port> CliWeb write path: dirty-only set,
//                                                 field errors, add, remove w/ confirm
//                                                 across a reorder, typed + free verbs
//   qorejs wui-dom-check.js cli-admin <host:port> examples/wui/cli-admin.qml: sql add/remove
//                                                 via the forms, qobject set, live /proc
//   qorejs wui-dom-check.js cli-hostile <host:port> <cookie>
//                                                 readOnly viewer: zero write controls in
//                                                 the dump (readOnly = never created)
//   qorejs wui-dom-check.js hooks <host:port>     client hooks (fixtures/wui-hooks.qml):
//                                                 lifecycle, emit, push, a late Wui.hook
//   qorejs wui-dom-check.js hooks-hostile <host:port>  raw hook frames vs rule 7
//   qorejs wui-dom-check.js caps <host:port>      capability elements (fixtures/wui-capabilities.qml,
//                                                 §9.12a): Clipboard, Notification, SoundEffect,
//                                                 PositionSource
//                                                 against a fake navigator
//   qorejs wui-dom-check.js caps-bcast <host:port>  §9.12a rule 14: action routing on a
//                                                 broadcast page (fixtures/wui-capabilities-bcast.qml)
//   qorejs wui-dom-check.js dialog <host:port>   Dialog + showModal()/close()
//                                                 (fixtures/wui-dialog.qml, --broadcast)
//   qorejs wui-dom-check.js vocab <host:port>     SVG namespace + stateful HTML (§9.19a)
//   qorejs wui-dom-check.js ssr <host:port>       server-side first paint (§9.13b): the page
//                                                 request's HTML, hydration in place, the
//                                                 socket resuming the rendered session, a
//                                                 draft typed before it, reload-resume by
//                                                 cookie, the DNS-rebinding refusal
//   qorejs wui-dom-check.js ssr-path <host:port>  … a path-mode deep link + the remembered
//                                                   breakpoint
//   qorejs wui-dom-check.js ssr-hash <host:port>  … a hash route rendered from the
//                                                   remembered location, env correcting
//                                                 breakpoint (fixtures/wui-route-path.qml)
//   qorejs wui-dom-check.js ssr-broadcast <host:port>  … of a --broadcast document
//   qorejs wui-dom-check.js stall <host:port> [rows]  §9.6a measured (fixtures/wui-stall.qml):
//                                                 idle ping RTT, then tab B's RTT while tab
//                                                 A's handler blocks (spin, sqlite, json)
//   qorejs wui-dom-check.js stall-load <host:port> <tabs> <secs> <startAt> <rate>
//                                                 paced pings, raw RTTs (wui-stall-probe.sh)
//   qorejs wui-dom-check.js render <host:port>    any document: print its title + text
//   qorejs wui-dom-check.js login <host:port> <cookie>
//          a credentialed host: no cookie -> probe -> "unauthorized"; with the
//          session cookie (minted by the runner with curl — it stands in for
//          the browser's jar) the document sees Page.principal.
//
// exit() is deferred (quirk #7) — every failure path returns after it.
var Q = require('qore:httpserver');
var Wui = require('../../lib/web/wui.js');

var mode = argv[1], bind = argv[2], cookieArg = argv[3] || "";
var WS_URL = "ws://" + bind + "/wui";

var failed = false;
function fail(msg) { if (failed) return; failed = true; print("FAIL " + msg); exit(1); }
function pass(msg) { print("PASS " + msg); }
var guard = setTimeout(function () { fail("timeout in mode " + mode); }, 30000);

// --- a fake DOM: just what wui.js touches ------------------------------------
function Text(data) { this.nodeType = 3; this.data = data; this.parentNode = null; }
function Elem(tag) {
    this.nodeType = 1;
    this.tagName = tag.toUpperCase();
    this.childNodes = [];
    this.parentNode = null;
    this.attributes = {};
    this.style = {};
    this.className = "";
    this.listeners = {};
}
Object.defineProperty(Elem.prototype, "firstChild", {
    get: function () { return this.childNodes[0] || null; }
});
Elem.prototype.insertBefore = function (n, ref) {
    if (n.parentNode) n.parentNode.removeChild(n);
    var i = ref ? this.childNodes.indexOf(ref) : -1;
    if (i < 0) this.childNodes.push(n); else this.childNodes.splice(i, 0, n);
    n.parentNode = this;
    return n;
};
Elem.prototype.appendChild = function (n) { return this.insertBefore(n, null); };
[Elem.prototype, Text.prototype].forEach(function (proto) {
    Object.defineProperty(proto, "previousSibling", { get: function () {
        var s = this.parentNode ? this.parentNode.childNodes : [], i = s.indexOf(this);
        return i > 0 ? s[i - 1] : null;
    } });
    Object.defineProperty(proto, "nextSibling", { get: function () {
        var s = this.parentNode ? this.parentNode.childNodes : [], i = s.indexOf(this);
        return i >= 0 && i + 1 < s.length ? s[i + 1] : null;
    } });
});
Elem.prototype.removeChild = function (n) {
    var i = this.childNodes.indexOf(n);
    if (i >= 0) this.childNodes.splice(i, 1);
    n.parentNode = null;
    return n;
};
Elem.prototype.setAttribute = function (k, v) { this.attributes[k] = String(v); };
Elem.prototype.removeAttribute = function (k) {
    delete this.attributes[k];
    if (k === "style") this.style = {};
};
Elem.prototype.getAttribute = function (k) { return k in this.attributes ? this.attributes[k] : null; };
Elem.prototype.addEventListener = function (type, fn) {
    (this.listeners[type] || (this.listeners[type] = [])).push(fn);
};
Elem.prototype.removeEventListener = function (type, fn) {
    var l = this.listeners[type] || [], i = l.indexOf(fn);
    if (i >= 0) l.splice(i, 1);
};
Elem.prototype.dispatch = function (type, init) {
    var e = { type: type, defaultPrevented: false,
              preventDefault: function () { this.defaultPrevented = true; } };
    for (var k in (init || {})) e[k] = init[k];
    (this.listeners[type] || []).slice().forEach(function (fn) { fn(e); });
    return e;
};
// Focus, as far as wui.js can observe it: one focused element per process
// (each mode drives one document), blur/focus events on the change.
var focusedEl = null;
Elem.prototype.focus = function () {
    if (focusedEl === this) return;
    var prev = focusedEl;
    focusedEl = this;
    if (prev) prev.dispatch("blur");
    this.dispatch("focus");
};
Elem.prototype.setSelectionRange = function (a, b) { this.selectionStart = a; this.selectionEnd = b; };
// <dialog>, as far as wui.js can observe it: showModal sets `open`, close
// clears it and fires `close` (that event is what makes Dialog.closed
// testable here). Only DIALOG elements get them — like a real browser, so
// the patcher's typeof guard is exercised honestly.
Object.defineProperty(Elem.prototype, "showModal", {
    get: function () {
        if (this.tagName !== "DIALOG") return undefined;
        var self = this;
        return function () { self.attributes.open = ""; };
    }
});
Object.defineProperty(Elem.prototype, "close", {
    get: function () {
        if (this.tagName !== "DIALOG") return undefined;
        var self = this;
        return function () {
            if (!("open" in self.attributes)) return;   // already closed: no-op, no event
            delete self.attributes.open;
            self.dispatch("close");
        };
    }
});
Elem.prototype.text = function () {
    return this.childNodes.map(function (c) { return c.nodeType === 3 ? c.data : c.text(); }).join("");
};
Object.defineProperty(Elem.prototype, "textContent", { get: function () { return this.text(); } });
function FakeDocument() {
    this.title = "";
    this.head = new Elem("head");
    this.body = new Elem("body");
    this.root = new Elem("div");
    this.body.appendChild(this.root);
}
Object.defineProperty(FakeDocument.prototype, "activeElement", {
    get: function () { return focusedEl; }
});
FakeDocument.prototype.createElement = function (t) { return new Elem(t); };
// SVG elements keep their tag case (linearGradient) and namespace, like a
// browser; an HTML Elem's namespaceURI is XHTML.
var XHTML_NS = "http://www.w3.org/1999/xhtml";
Elem.prototype.namespaceURI = XHTML_NS;
FakeDocument.prototype.createElementNS = function (ns, t) {
    var e = new Elem(t);
    e.namespaceURI = ns;
    if (ns !== XHTML_NS) e.tagName = t;
    return e;
};

// --- a fake window: location + history + matchMedia + sessionStorage ----------
// Enough of the browser's navigation model for wui.js: pushState/replaceState
// fire nothing (as in a browser), back() fires popstate, a native hash link is
// `followHash` (hashchange), and `resize` flips the max-width queries whose
// answer changed, firing their `change` listeners.
function FakeWindow(href, width) {
    var self = this, store = {};
    this.listeners = {};
    this.location = { pathname: "/", search: "", hash: "" };
    this.width = width || 1000;
    this.mqls = [];
    this.sessionStorage = {
        getItem: function (k) { return k in store ? store[k] : null; },
        setItem: function (k, v) { store[k] = String(v); },
        removeItem: function (k) { delete store[k]; }
    };
    var snap = function () {
        return { pathname: self.location.pathname, search: self.location.search, hash: self.location.hash };
    };
    this._set = function (h) {
        if (h.charAt(0) === "#") { self.location.hash = h; return; }
        var i = h.indexOf("#"), before = i < 0 ? h : h.slice(0, i);
        self.location.hash = i < 0 ? "" : h.slice(i);
        var q = before.indexOf("?");
        self.location.pathname = q < 0 ? before : before.slice(0, q);
        self.location.search = q < 0 ? "" : before.slice(q);
    };
    this.entries = [];
    this.at = -1;
    this.history = {
        pushState: function (st, t, h) {
            self._set(h);
            self.entries.length = self.at + 1;
            self.entries.push(snap());
            self.at++;
        },
        replaceState: function (st, t, h) { self._set(h); self.entries[self.at] = snap(); },
        back: function () {
            if (self.at <= 0) return;
            self.at--;
            var e = self.entries[self.at];
            self.location.pathname = e.pathname; self.location.search = e.search; self.location.hash = e.hash;
            setTimeout(function () { self.dispatch("popstate"); }, 0);
        }
    };
    this.matchMedia = function (q) {
        var m = /max-width:\s*(\d+)px/.exec(q);
        var l = { media: q, max: m ? Number(m[1]) : Infinity, fns: [],
                  addEventListener: function (t, fn) { this.fns.push(fn); } };
        l.matches = self.width <= l.max;
        self.mqls.push(l);
        return l;
    };
    this._set(href || "/");
    this.entries.push(snap());
    this.at = 0;
}
FakeWindow.prototype.addEventListener = function (t, fn) {
    (this.listeners[t] || (this.listeners[t] = [])).push(fn);
};
FakeWindow.prototype.dispatch = function (t) {
    (this.listeners[t] || []).slice().forEach(function (fn) { fn({ type: t }); });
};
FakeWindow.prototype.followHash = function (h) {
    this.history.pushState(null, "", h);
    this.dispatch("hashchange");
};
FakeWindow.prototype.resize = function (w) {
    this.width = w;
    this.mqls.forEach(function (l) {
        var now = w <= l.max;
        if (now === l.matches) return;
        l.matches = now;
        l.fns.forEach(function (fn) { fn({ matches: now }); });
    });
};
FakeDocument.prototype.createTextNode = function (d) { return new Text(d); };
FakeDocument.prototype.getElementById = function () { return this.root; };

function hasClass(el, c) { return (" " + el.className + " ").indexOf(" " + c + " ") >= 0; }
function all(el, pred, out) {
    out = out || [];
    if (el.nodeType !== 1) return out;
    if (pred(el)) out.push(el);
    el.childNodes.forEach(function (c) { all(c, pred, out); });
    return out;
}
function byClass(el, c) { return all(el, function (e) { return hasClass(e, c); }); }
function kids(el) { return el.childNodes.filter(function (c) { return c.nodeType === 1; }); }

function byKey(el, k) {
    if (el.nodeType !== 1) return null;
    if (el.attributes["data-k"] === k) return el;
    for (var i = 0; i < el.childNodes.length; i++) {
        var r = byKey(el.childNodes[i], k);
        if (r) return r;
    }
    return null;
}

// --- browser WebSocket API over qore's ----------------------------------------
var shimOrigin = "", shimCookie = "";
var wsTaps = [];   // run after every frame is applied — the stall probe's stopwatch
function BrowserWS(url) {
    var self = this, ws = new Q.WebSocket(), done = false;
    this.readyState = 0;
    function closeOnce(code, reason) {
        if (done) return;
        done = true;
        self.readyState = 3;
        if (self.onclose) self.onclose({ code: code, reason: reason || "" });
    }
    ws.connected.connect(function () { self.readyState = 1; if (self.onopen) self.onopen({}); });
    ws.message.connect(function (t) {
        if (self.onmessage) self.onmessage({ data: t });
        wsTaps.slice().forEach(function (fn) { fn(); });
    });
    ws.closed.connect(function (code, reason) { closeOnce(code, reason); });
    ws.error.connect(function (e) {
        if (self.onerror) self.onerror({ message: e });
        if (self.readyState !== 1) closeOnce(1006, String(e));
    });
    this.send = function (t) { ws.send(t); };
    this.close = function (c, r) { if (!done) ws.close(c || 1000, r || ""); };
    var headers = {};
    if (shimOrigin) headers["Origin"] = shimOrigin;
    if (shimCookie) headers["Cookie"] = shimCookie;
    ws.open(url, { headers: headers });
}

// Poll until pred() is truthy (or fail after `ms`).
function until(what, pred, ms) {
    return new Promise(function (resolve, reject) {
        var t0 = Date.now();
        (function tick() {
            var v;
            try { v = pred(); } catch (e) { v = false; }
            if (v) return resolve(v);
            if (Date.now() - t0 > (ms || 3000)) return reject(new Error("never: " + what));
            setTimeout(tick, 10);
        })();
    });
}
function sleep(ms) { return new Promise(function (r) { setTimeout(r, ms); }); }

// --- a server-rendered page (§9.13b) -------------------------------------------
// The page request as a browser makes it, and the page cut back into what the
// browser would have parsed: <title>, the server's stylesheet links, #wui's
// attributes and content, the #wui-boot JSON.
var pageNam = null;
function fetchPage(path, headers) {
    var N = require('qore:network');
    if (!pageNam) pageNam = new N.QNetworkAccessManager();
    var req = new N.QNetworkRequest("http://" + bind + path);
    req.setRawHeader("Accept", "text/html,application/xhtml+xml");
    for (var h in (headers || {})) req.setRawHeader(h, headers[h]);
    var reply = pageNam.get(req);
    return signalToPromise(reply, "finished").then(function () {
        return { status: reply.statusCode(), body: reply.readAll().toString(),
                 setCookie: reply.rawHeader("Set-Cookie") };
    });
}
function cutPage(html) {
    var out = { title: "", links: [], boot: null, rootAttrs: "", inner: "" };
    var t = /<title>([^<]*)<\/title>/.exec(html);
    out.title = t ? unescapeHtml(t[1]) : "";
    var re = /<link rel="stylesheet" data-wui-sheet href="([^"]*)">/g, m;
    while ((m = re.exec(html))) out.links.push(unescapeHtml(m[1]));
    var b = /<script type="application\/json" id="wui-boot">([\s\S]*?)<\/script>/.exec(html);
    out.boot = b ? JSON.parse(b[1]) : null;
    var start = html.indexOf('<div id="wui"'), veil = html.indexOf('<div id="wui-veil"');
    var open = html.indexOf(">", start);
    out.rootAttrs = html.slice(start + '<div id="wui"'.length, open);
    out.inner = html.slice(open + 1, html.lastIndexOf("</div>", veil));
    out.veiled = html.indexOf('<div id="wui-veil" class="on"') >= 0;
    return out;
}
function unescapeHtml(t) {
    return t.replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&quot;/g, '"')
            .replace(/&#39;/g, "'").replace(/&amp;/g, "&");
}
// The server's HTML is generated, hence regular: a tag is <name attr="v" bare>,
// text is escaped, void elements have no end tag. Parsed into the fake DOM as a
// browser would, including the properties its parser reflects.
var VOIDS = { area: 1, base: 1, br: 1, col: 1, embed: 1, hr: 1, img: 1, input: 1, link: 1,
              meta: 1, source: 1, track: 1, wbr: 1 };
function parseHtml(doc, parent, html) {
    var re = /<\/([a-zA-Z0-9-]+)\s*>|<([a-zA-Z][a-zA-Z0-9-]*)((?:\s+[^\s=>]+(?:="[^"]*")?)*)\s*>|([^<]+)/g;
    var stack = [parent], m;
    while ((m = re.exec(html))) {
        var top = stack[stack.length - 1];
        if (m[1]) {
            for (var i = stack.length - 1; i > 0; i--)
                if (stack[i].tagName === m[1].toUpperCase()) { stack.length = i; break; }
        } else if (m[2]) {
            var tag = m[2].toLowerCase(), el = doc.createElement(tag);
            var ar = /([^\s=>]+)(?:="([^"]*)")?/g, a;
            while ((a = ar.exec(m[3] || ""))) {
                var name = a[1], val = unescapeHtml(a[2] === undefined ? "" : a[2]);
                el.setAttribute(name, val);
                if (name === "class") el.className = val;
                else if (name === "style") val.split(";").forEach(function (d) {
                    var c = d.indexOf(":");
                    if (c > 0) el.style[d.slice(0, c).trim().replace(/-([a-z])/g, function (x, l) { return l.toUpperCase(); })] = d.slice(c + 1).trim();
                });
                else if (name === "value" || name === "type") el[name] = val;
                else if (name === "disabled" || name === "checked") el[name] = true;
            }
            top.appendChild(el);
            if (!VOIDS[tag]) stack.push(el);
        } else {
            top.appendChild(doc.createTextNode(unescapeHtml(m[4])));
        }
    }
}
// A fake document as the browser has it after parsing the page.
function docFromPage(pg) {
    var d = new FakeDocument();
    d.title = pg.title;
    pg.links.forEach(function (h) {
        var l = d.createElement("link");
        l.setAttribute("rel", "stylesheet"); l.setAttribute("data-wui-sheet", ""); l.setAttribute("href", h);
        d.head.appendChild(l);
    });
    parseHtml(d, d.root, pg.inner);
    return d;
}
function stamped(el) { return all(el, function (e) { return e.getAttribute("data-wid") !== null; }).length; }

// -----------------------------------------------------------------------------
function sheets(d) {
    return d.head.childNodes.filter(function (c) { return c.tagName === "LINK"; })
        .map(function (l) { return l.attributes.href; }).join(",");
}

if (mode === "dom") {
    var appLink = null;
    var doc = new FakeDocument();
    var app = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: doc, root: doc.root,
                            debounce: 40, minDelay: 100, maxDelay: 200 });
    var k = function (key) { return byKey(doc.root, key); };
    var title = function () { return k("title").text(); };
    var sent = 0;
    // Count outbound frames: the provenance check below needs "no echo" to be
    // an observation, not an absence of evidence.
    var origSend = app._send;
    app._send = function (f) { sent++; return origSend.call(this, f); };

    until("ready", function () { return app.status === "open"; }).then(function () {
        // --- the first dump -------------------------------------------------
        if (doc.title !== "fixture") throw new Error("document.title " + doc.title);
        // Element styles first (first use first, deduplicated), then the page's.
        if (sheets(doc) !== "victim.css,shared.css,app.css") throw new Error("stylesheets: " + sheets(doc));
        appLink = doc.head.childNodes[2];
        if (title() !== "clicks=0 draft=seed") throw new Error("h1 " + title());
        if (k("draft").value !== "seed") throw new Error("input value " + k("draft").value);
        if (k("flag").type !== "checkbox") throw new Error("enum type -> " + k("flag").type);
        if (k("shown").style.display !== "none") throw new Error("visible:false not display:none");
        if (k("shown").className !== "note big") throw new Error("classes " + k("shown").className);
        if (k("entered").style.color !== "red") throw new Error("css map");
        if (k("locked").disabled !== true) throw new Error("disabled prop");
        if (k("inert").listeners.click) throw new Error("a listener on a button with no handler");
        if (!k("inc").listeners.click) throw new Error("no listener on the handled button");
        if (k("box").childNodes.length !== 2) throw new Error("box children");
        if (k("opt-blank").getAttribute("value") !== "") throw new Error("Option value \"\" dropped");
        if (k("opt-text").getAttribute("value") !== null) throw new Error("unset Option value set");
        if (k("opt-x").getAttribute("value") !== "x") throw new Error("Option value x");
        if (k("tab0").tabIndex !== 0) throw new Error("tabIndex 0 dropped: " + k("tab0").tabIndex);
        pass("first dump: tree, text, attrs, props, enum, css, classes, visible, listeners, stylesheets");

        // --- an event round trip ------------------------------------------
        var e = k("inc").dispatch("click");
        if (!e.defaultPrevented) throw new Error("handled click not preventDefault'ed");
        return until("click reached the page", function () { return title() === "clicks=1 draft=seed"; });
    }).then(function () {
        pass("click -> server state -> DOM");

        // --- typing: debounced write-back, no echo ------------------------
        var inp = k("draft");
        inp.value = "hel"; inp.dispatch("input");
        inp.value = "hello"; inp.dispatch("input");
        sent = 0;
        return until("debounced write", function () { return title() === "clicks=1 draft=hello"; });
    }).then(function () {
        if (sent !== 1) throw new Error("two keystrokes sent " + sent + " frames (debounce)");
        if (k("draft").value !== "hello") throw new Error("echo clobbered the input");
        pass("typing: one debounced set, page state follows, no echo");

        // --- a click on ANOTHER node flushes this one's pending write first
        var inp0 = k("draft");
        inp0.value = "racy";
        inp0.dispatch("input");                      // pending (debounced)
        k("save").dispatch("click");                 // at once — no wait
        return until("save saw the typed value", function () { return k("saved").text() !== ""; });
    }).then(function () {
        if (k("saved").text() !== "racy") throw new Error("Save saw " + k("saved").text() + " (click overtook the typing)");
        pass("an event flushes EVERY node's pending write first (Save after typing)");

        // --- Enter: the payload carries the value, the server clears it ----
        var inp = k("draft");
        inp.value = "submitted text";
        inp.dispatch("input");                       // pending, not yet flushed
        var e = inp.dispatch("keydown", { key: "Enter" });
        if (!e.defaultPrevented) throw new Error("handled Enter not preventDefault'ed");
        return until("server cleared the input", function () {
            return k("entered").text() === "submitted text" && inp.value === "";
        });
    }).then(function () {
        var n = app.nodes[Object.keys(app.nodes).filter(function (id) {
            return app.nodes[id].el === k("draft"); })[0]];
        if (!(n.epoch.value >= 1)) throw new Error("server write carried no epoch");
        pass("Enter: value in the payload, deliberate server write wins (epoch " + n.epoch.value + ")");
        if (k("esc").text() !== "submitted text" || all(k("esc"), function (e) { return e.tagName === "B"; }).length !== 1)
            throw new Error("escapeHtml: " + k("esc").text());

        // --- a keydown that is not Enter is not relayed --------------------
        sent = 0;
        k("draft").dispatch("keydown", { key: "a" });
        if (sent !== 0) throw new Error("a non-Enter key was relayed");

        // --- checkbox: immediate write, visibility follows -----------------
        var cb = k("flag");
        cb.checked = true;
        cb.dispatch("input");                        // browsers fire both; value must not go up
        cb.dispatch("change");
        return until("flag on", function () { return k("shown").style.display === ""; });
    }).then(function () {
        pass("checkbox -> checked written -> visible:true restores display");

        // --- a disabled control: the patcher relays nothing it has no handler
        // for, and the server drops a click on a disabled node (rule 3) ------
        var before = title();
        k("locked").dispatch("click");
        return sleep(150).then(function () {
            if (title() !== before) throw new Error("a disabled button's handler ran");
        });
    }).then(function () {
        pass("disabled control: click dropped server-side");

        // --- html: sanitized, built node by node, children after it --------
        var rich = k("rich");
        if (rich.text() !== "lead bold bad ok <3 abcchild") throw new Error("html text: " + rich.text());
        var tags = all(rich, function () { return true; }).map(function (e) { return e.tagName; }).join(",");
        if (tags !== "P,B,A,A,EM,I,SPAN") throw new Error("html tags: " + tags);
        var as = all(rich, function (e) { return e.tagName === "A"; });
        if ("href" in as[0].attributes || "onclick" in as[0].attributes)
            throw new Error("javascript: href / onclick survived");
        if (as[1].attributes.href !== "https://example.com/?a=1&b=2" || as[1].attributes["class"] !== "ext")
            throw new Error("allowed link attrs: " + JSON.stringify(as[1].attributes));
        if (kids(rich)[kids(rich).length - 1].tagName !== "SPAN") throw new Error("children not after html");
        // An update replaces the markup in place; the child stays last.
        for (var c = 0; c < 4; c++) k("inc").dispatch("click");
        return until("html update", function () { return k("rich").text() === "lead changedchild"; });
    }).then(function () {
        if (kids(k("rich")).map(function (e) { return e.tagName; }).join(",") !== "I,SPAN")
            throw new Error("html update left nodes behind");
        pass("html: allow-list sanitized (script/img/onclick/javascript: gone), updates in place");

        // --- a handler that comes and goes on a live page ---------------------
        var wired = function () {
            var id = Object.keys(app.nodes).filter(function (i) { return app.nodes[i].el === k("late"); })[0];
            return Object.keys(app.nodes[id].listeners).length;
        };
        if (wired() !== 0) throw new Error("the browser listens for an event nobody handles");
        k("arm").dispatch("click");
        return until("wired", function () { return wired() === 1; }).then(function () {
            k("late").dispatch("click");
            return until("handled", function () { return k("late").text() === "late!"; });
        }).then(function () {
            k("disarm").dispatch("click");
            return until("unwired", function () { return wired() === 0; });
        });
    }).then(function () {
        pass("a handler connected later is wired, a cut one is not listened for");

        // --- a node the server destroys --------------------------------------
        k("kill").dispatch("click");
        return until("victim removed", function () {
            return !k("victim") && k("box").childNodes.length === 1 && k("box").text() === "survivor";
        });
    }).then(function () {
        pass("server-side destroy -> rm");
        if (sheets(doc) !== "shared.css,app.css") throw new Error("after destroy: " + sheets(doc));
        if (doc.head.childNodes[1] !== appLink) throw new Error("an unchanged stylesheet was re-added");
        pass("element styles: removed with their last element, shared ones and page sheets untouched");
        if (k("who").text() !== "principal=") throw new Error("principal " + k("who").text());

        // --- isolation: a second connection is a separate instance ---------
        var doc2 = new FakeDocument();
        var app2 = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: doc2, root: doc2.root });
        return until("second app", function () { return app2.status === "open"; }).then(function () {
            var t2 = byKey(doc2.root, "title").text();
            if (t2 !== "clicks=0 draft=seed") throw new Error("second session saw " + t2);
            if (!byKey(doc2.root, "victim")) throw new Error("second session lost the victim");
            app2.close();
            pass("per-connection instance: the second tab starts fresh");
        });
    }).then(function () {
        clearTimeout(guard);
        print("DOM OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

// -----------------------------------------------------------------------------
} else if (mode === "hostile") {
    // A raw client — no patcher, no good manners (the rung5-acl.js pattern).
    var ws = new Q.WebSocket();
    var frames = [], closedCode = -1;
    ws.message.connect(function (t) { frames.push(JSON.parse(t)); });
    ws.closed.connect(function (code) { closedCode = code; });
    function id(key) {
        var f = frames.filter(function (x) {
            return x.t === "ins" && x.props && x.props.attrs && x.props.attrs["data-k"] === key; })[0];
        return f ? f.id : -1;
    }
    function textOf(key) {
        var i = id(key), v = null;
        frames.forEach(function (f) {
            if (f.t === "ins" && f.id === i) v = f.props.text;
            if (f.t === "prop" && f.id === i && f.name === "text") v = f.value;
        });
        return v;
    }
    function raw(o) { ws.send(JSON.stringify(o)); }
    ws.open(WS_URL, {});

    until("dump", function () { return frames.some(function (f) { return f.t === "ready"; }); }).then(function () {
        raw({ t: "ev", id: id("inert"), name: "clicked", args: [] });              // rule 2
        raw({ t: "ev", id: 9999, name: "clicked", args: [] });                      // rule 1
        raw({ t: "set", id: id("title"), name: "text", value: "pwned" });           // rule 4
        raw({ t: "set", id: id("draft"), name: "value", value: 42, epoch: 0 });     // rule 5 type
        raw({ t: "ev", id: id("inc"), name: "clicked", args: ["extra"] });          // rule 5 arity
        raw({ t: "ev", id: id("inc"), name: "nope", args: [] });                    // not an event
        raw({ t: "ev", id: id("locked"), name: "clicked", args: [] });              // rule 3 (silent)
        raw({ t: "ev", id: id("inc"), name: "clicked", args: [] });                 // the one good frame
        return until("the good click", function () { return textOf("title") === "clicks=1 draft=seed"; });
    }).then(function () {
        if (textOf("title").indexOf("pwned") >= 0) throw new Error("server-owned text was written");
        pass("whitelist: forged/unknown/off-schema frames refused, the valid one applied");

        // Stale epoch: the server makes a deliberate write (epoch 1); a client
        // edit tagged with the older epoch must lose.
        raw({ t: "ev", id: id("draft"), name: "enterPressed", args: ["x"] });       // server clears draft
        return until("server write", function () {
            return frames.some(function (f) { return f.t === "prop" && f.id === id("draft") && f.epoch === 1; });
        });
    }).then(function () {
        raw({ t: "set", id: id("draft"), name: "value", value: "stale", epoch: 0 });
        raw({ t: "set", id: id("draft"), name: "value", value: "fresh", epoch: 1 });
        return until("fresh applied", function () { return textOf("title") === "clicks=1 draft=fresh"; });
    }).then(function () {
        pass("stale-epoch write dropped, current-epoch write applied");

        // Rule 6: enough violations close the connection (policy violation).
        for (var i = 0; i < 25; i++) raw({ t: "ev", id: 424242, name: "clicked", args: [] });
        return until("closed by policy", function () { return closedCode >= 0; });
    }).then(function () {
        if (closedCode !== 1008) throw new Error("close code " + closedCode);
        pass("repeated violations close the connection (1008)");
        clearTimeout(guard);
        print("HOSTILE OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "list") {
    // The keyed Repeater on the wire: which frames each kind of update costs,
    // and that the browser's DOM nodes — with an edit in progress — survive.
    var docK = new FakeDocument();
    var appK = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docK, root: docK.root,
                             debounce: 40 });
    var kk = function (key) { return byKey(docK.root, key); };
    var frames = [];
    var origFrame = appK._frame;
    appK._frame = function (f) { frames.push(f); return origFrame.call(this, f); };
    var types = function () {
        var c = {};
        frames.forEach(function (f) { c[f.t] = (c[f.t] || 0) + 1; });
        return c;
    };
    var order = function () {
        return kids(kk("list")).map(function (e) { return e.attributes["data-k"]; }).join(",");
    };
    var edit2, label3;
    var survived = function (where) {
        if (kk("edit2") !== edit2) throw new Error(where + ": the edited row's input was recreated");
        if (edit2.value !== "half-typed") throw new Error(where + ": edit value " + edit2.value);
        if (focusedEl !== edit2) throw new Error(where + ": focus lost");
    };

    until("open", function () { return appK.status === "open"; }).then(function () {
        if (order() !== "head,row1,row2,row3,row4,tail") throw new Error("order " + order());
        if (kk("label2").text() !== "1:two") throw new Error("label2 " + kk("label2").text());
        pass("first dump: delegates in the Repeater's slot, between static siblings");

        edit2 = kk("edit2");
        kk("label2").dispatch("dblclick");
        return until("focus frame", function () { return focusedEl === edit2; });
    }).then(function () {
        pass("Element.focus() -> focus frame -> the browser focuses the row's input");

        edit2.value = "half-typed";
        edit2.dispatch("input");                     // still pending (debounced)
        frames = [];
        kk("toggle1").dispatch("click");
        return until("row1 done", function () { return hasClass(kk("row1"), "done"); });
    }).then(function () {
        var c = types();
        if (c.ins || c.rm || c.mv) throw new Error("a toggle touched the node set: " + JSON.stringify(c));
        if (c.prop !== 1) throw new Error("a toggle cost " + c.prop + " prop frames, want 1");
        survived("toggle");
        pass("toggle another row: ONE prop frame; the edit in progress survives (node, value, focus)");

        frames = [];
        label3 = Object.keys(appK.nodes).filter(function (id) {
            return appK.nodes[id].el === kk("label3"); })[0];
        kk("remove3").dispatch("click");
        return until("row3 gone", function () { return !kk("row3"); });
    }).then(function () {
        // A removed row's node id is dead server-side (rule 1). A click can race
        // the removal, so no number of them closes the connection: the rest of
        // this test runs on it.
        for (var late = 0; late < 30; late++)
            appK._ws.send(JSON.stringify({ t: "ev", id: Number(label3), name: "doubleClicked", args: [] }));
        var c = types();
        if (c.rm !== 1 || c.ins || c.mv) throw new Error("remove cost " + JSON.stringify(c));
        if (order() !== "head,row1,row2,row4,tail") throw new Error("order " + order());
        if (kk("label4").text() !== "2:four") throw new Error("index not updated: " + kk("label4").text());
        survived("remove");
        pass("remove another row: one rm, later indices update, the edit survives");

        frames = [];
        kk("reverse").dispatch("click");
        return until("reversed", function () { return order() === "head,row4,row2,row1,tail"; });
    }).then(function () {
        var c = types();
        if (c.ins || c.rm || !c.mv) throw new Error("reverse cost " + JSON.stringify(c));
        if (kk("label4").text() !== "0:four" || kk("label1").text() !== "2:one")
            throw new Error("indices after reverse");
        survived("reverse");
        pass("reorder: " + c.mv + " mv, no ins/rm — DOM nodes move, the edit survives");

        edit2.dispatch("keydown", { key: "Enter" });
        return until("commit", function () { return kk("committed").text() === "2=half-typed"; });
    }).then(function () {
        pass("the edit commits from its row afterwards");

        frames = [];
        kk("add").dispatch("click");
        return until("row5", function () { return kk("row5"); });
    }).then(function () {
        var c = types();
        if (c.rm || c.mv || c.ins !== 3) throw new Error("append cost " + JSON.stringify(c));
        if (order() !== "head,row4,row2,row1,row5,tail") throw new Error("order " + order());
        pass("append: one row (3 nodes) inserted before the static tail");

        kk("dup").dispatch("click");
        return until("dup", function () { return kk("label2") && kk("label2").text() === "3:dup"; });
    }).then(function () {
        if (order() !== "head,row4,row1,row5,row2,tail") throw new Error("order " + order());
        if (kk("edit2") !== edit2) throw new Error("a duplicate key recreated the row");
        pass("duplicate key: the last row wins, the delegate is kept");

        kk("more").dispatch("click");
        return until("n=3", function () { return kk("count").text() === "n0n1n2"; });
    }).then(function () {
        pass("count model");
        if (kk("words").text() !== "0=alpha1=beta") throw new Error("words " + kk("words").text());
        kk("push").dispatch("click");
        return until("gamma", function () { return kk("words").text() === "0=alpha1=beta2=gamma"; });
    }).then(function () {
        pass("unkeyed list + a delegate with required modelData/index");
        clearTimeout(guard);
        print("LIST OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "todo") {
    // TodoMVC (examples/wui/todo.qml) through its own class names — the §6.5
    // acceptance test is the editing row surviving the other rows' updates.
    var docT = new FakeDocument();
    var winT = new FakeWindow("/");
    var appT = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docT, root: docT.root,
                             window: winT, debounce: 40 });
    var q = function (c) { return byClass(docT.root, c)[0]; };
    var rows = function () { return kids(q("todo-list")); };
    var labelOf = function (li) {
        return all(li, function (e) { return e.tagName === "LABEL"; })[0];
    };
    var titles = function () { return rows().map(function (li) { return labelOf(li).text(); }).join("|"); };
    var countText = function () { return q("todo-count").text(); };
    var enter = function (input, text) {
        input.value = text;
        input.dispatch("input");
        return input.dispatch("keydown", { key: "Enter" });
    };
    var add = function (text) {
        var n = rows().length;
        enter(q("new-todo"), text);
        return until("added " + text, function () { return rows().length === n + 1; });
    };
    var walk, walkEdit;
    var stillEditing = function (where) {
        if (rows().indexOf(walk) < 0) throw new Error(where + ": the editing row was recreated");
        if (!hasClass(walk, "editing")) throw new Error(where + ": left editing mode");
        if (byClass(walk, "edit")[0] !== walkEdit) throw new Error(where + ": edit input recreated");
        if (walkEdit.value !== "walk the dog") throw new Error(where + ": edit value " + walkEdit.value);
        if (focusedEl !== walkEdit) throw new Error(where + ": focus lost");
    };

    until("open", function () { return appT.status === "open"; }).then(function () {
        if (docT.title !== "Wui • TodoMVC") throw new Error("title " + docT.title);
        if (focusedEl !== q("new-todo")) throw new Error("new-todo not focused at start");
        if (q("main").style.display !== "none" || q("footer").style.display !== "none")
            throw new Error("main/footer shown with no todos");
        pass("start: empty list, main + footer hidden, the new-todo input focused");
        return add("buy milk");
    }).then(function () { return add("walk dog"); })
      .then(function () { return add("write tests"); })
      .then(function () {
        if (titles() !== "buy milk|walk dog|write tests") throw new Error("titles " + titles());
        if (q("new-todo").value !== "") throw new Error("new-todo not cleared");
        if (countText() !== "3 items left") throw new Error("count " + countText());
        if (kids(q("todo-count")).map(function (e) { return e.tagName; }).join() !== "STRONG")
            throw new Error("count markup");
        pass("add three: Enter carries the text, the server clears the input");

        walk = rows()[1];
        walkEdit = byClass(walk, "edit")[0];
        labelOf(walk).dispatch("dblclick");
        return until("editing", function () {
            return hasClass(walk, "editing") && focusedEl === walkEdit && walkEdit.value === "walk dog";
        });
    }).then(function () {
        pass("double-click: the row enters editing, its input is filled and focused");
        walkEdit.value = "walk the dog";
        walkEdit.dispatch("input");

        var t = byClass(rows()[0], "toggle")[0];
        t.checked = true;
        t.dispatch("change");
        return until("first done", function () { return hasClass(rows()[0], "completed"); });
    }).then(function () {
        stillEditing("toggle");
        if (countText() !== "2 items left") throw new Error("count " + countText());
        pass("ACCEPTANCE: another row toggled — the edit in progress survives");

        byClass(rows()[2], "destroy")[0].dispatch("click");
        return until("third removed", function () { return rows().length === 2; });
    }).then(function () {
        stillEditing("remove");
        pass("ACCEPTANCE: another row removed — the edit in progress survives");

        walkEdit.dispatch("keydown", { key: "Enter" });
        return until("renamed", function () {
            return titles() === "buy milk|walk the dog" && !hasClass(walk, "editing");
        });
    }).then(function () {
        pass("Enter commits the edit");

        labelOf(walk).dispatch("dblclick");
        return until("editing again", function () { return hasClass(walk, "editing"); });
    }).then(function () {
        walkEdit.value = "zzz";
        walkEdit.dispatch("input");
        walkEdit.dispatch("keydown", { key: "Escape" });
        return until("cancelled", function () { return !hasClass(walk, "editing"); });
    }).then(function () {
        if (titles() !== "buy milk|walk the dog") throw new Error("Escape kept the edit: " + titles());
        pass("Escape discards the edit");

        labelOf(walk).dispatch("dblclick");
        return until("editing a third time", function () {
            return hasClass(walk, "editing") && walkEdit.value === "walk the dog";
        });
    }).then(function () {
        walkEdit.value = "walk the cat";
        walkEdit.dispatch("input");
        q("new-todo").focus();                       // blur the edit
        return until("blur commit", function () { return titles() === "buy milk|walk the cat"; });
    }).then(function () {
        pass("blur commits (the pending input is flushed before the event)");

        // The filters are plain hash links: the browser navigates natively
        // (the fake window's followHash), the Router follows.
        var links = all(q("filters"), function (e) { return e.tagName === "A"; });
        var e = links[1].dispatch("click");
        if (e.defaultPrevented || links[1].listeners.click) throw new Error("a plain link was intercepted");
        winT.followHash(links[1].attributes.href);
        return until("active filter", function () {
            return titles() === "walk the cat" && hasClass(links[1], "selected") && !hasClass(links[0], "selected");
        }).then(function () {
            winT.followHash(links[2].attributes.href);
            return until("completed filter", function () { return titles() === "buy milk"; });
        }).then(function () {
            winT.history.back();                     // back to #/active
            return until("back", function () { return titles() === "walk the cat"; });
        }).then(function () {
            winT.followHash(links[0].attributes.href);
            return until("all filter", function () { return titles() === "buy milk|walk the cat"; });
        });
    }).then(function () {
        pass("filters are URLs: #/active, #/completed, the back button, #/");

        q("clear-completed").dispatch("click");
        return until("cleared", function () {
            return titles() === "walk the cat" && q("clear-completed").style.display === "none";
        });
    }).then(function () {
        pass("Clear completed");

        add("one more");
        return until("two rows", function () { return rows().length === 2; });
    }).then(function () {
        var all_ = q("toggle-all");
        all_.checked = true;
        all_.dispatch("change");
        return until("all done", function () {
            return rows().every(function (li) { return hasClass(li, "completed"); }) &&
                   countText() === "0 items left";
        });
    }).then(function () {
        pass("toggle-all");

        walk = rows()[0];
        walkEdit = byClass(walk, "edit")[0];
        labelOf(walk).dispatch("dblclick");
        return until("editing to empty", function () { return hasClass(walk, "editing"); });
    }).then(function () {
        enter(walkEdit, "   ");
        return until("emptied", function () { return titles() === "one more"; });
    }).then(function () {
        pass("an edit to blank removes the todo");
        clearTimeout(guard);
        print("TODO OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "route" || mode === "path") {
    var pathMode = mode === "path";
    // Arrive by a deep link, in a narrow window: the FIRST dump must already be
    // on the right route and breakpoint (the env handshake).
    var winQ = new FakeWindow(pathMode ? "/todo/3?q=x" : "/#/todo/3?q=x", 500);
    var docQ = new FakeDocument();
    var framesQ = [];
    var appQ = new Wui.App({ url: WS_URL, WebSocket: BrowserWS, document: docQ, root: docQ.root,
                             window: winQ });
    var origQ = appQ._frame;
    appQ._frame = function (f) { framesQ.push(f); return origQ.call(this, f); };
    appQ.open();
    var kq = function (key) { return byKey(docQ.root, key); };
    var loc = function () { return winQ.location.pathname + winQ.location.search + winQ.location.hash; };
    var todoEl;

    until("open", function () { return appQ.status === "open"; }).then(function () {
        var ready = framesQ.map(function (f) { return f.t; }).indexOf("ready");
        var later = framesQ.slice(ready).filter(function (f) { return f.t === "prop" || f.t === "ins"; });
        if (later.length) throw new Error("the route/breakpoint changed AFTER the first dump");
        if (kq("path").text() !== "/todo/3?q=x") throw new Error("path " + kq("path").text());
        if (!kq("todo") || kq("todo").text() !== "todo 3" || kq("home")) throw new Error("route");
        if (kq("bp").text() !== "narrow" || kq("wide-only").style.display !== "none")
            throw new Error("breakpoint " + kq("bp").text());
        if (kq("nomatch").text() !== "/todo/3 null") throw new Error("match() miss: " + kq("nomatch").text());
        pass("deep link + narrow window: right route, params, query and breakpoint in the first dump");
        todoEl = kq("todo");

        if (pathMode) {
            var e = docQ.root.dispatch("click", { target: kq("to-b"), button: 0 });
            if (!e.defaultPrevented) throw new Error("a same-origin link was not intercepted");
        } else {
            winQ.followHash("#/b");
        }
        return until("page b", function () { return kq("b") && !kq("todo"); });
    }).then(function () {
        if (loc() !== (pathMode ? "/b" : "/#/b")) throw new Error("location " + loc());
        pass(pathMode ? "a plain link: intercepted, pushed, routed — no reload"
                      : "a hash link: hashchange -> route");

        kq("go").dispatch("click");
        return until("navigate()", function () { return kq("todo") && kq("todo").text() === "todo 7"; });
    }).then(function () {
        if (loc() !== (pathMode ? "/todo/7" : "/#/todo/7")) throw new Error("nav location " + loc());
        pass("Router.navigate() -> nav frame -> pushState");
        todoEl = kq("todo");
        if (pathMode) {
            winQ.history.pushState(null, "", "/todo/8");
            winQ.dispatch("popstate");
        } else {
            winQ.followHash("#/todo/8");
        }
        return until("todo 8", function () { return kq("todo") && kq("todo").text() === "todo 8"; });
    }).then(function () {
        if (kq("todo") !== todoEl) throw new Error("a params change recreated the route's delegate");
        pass("params change keeps the delegate");

        kq("back").dispatch("click");
        return until("back", function () { return kq("todo") && kq("todo").text() === "todo 7"; });
    }).then(function () {
        pass("Router.back() -> history.back() -> popstate -> route");

        var before = framesQ.length;
        winQ.resize(1300);
        return until("wide", function () {
            return kq("bp").text() === "wide" && kq("wide-only").style.display === "";
        }).then(function () {
            var sent = 0, orig = appQ._send;
            appQ._send = function (f) { if (f.t === "bp") sent++; return orig.call(this, f); };
            winQ.resize(1400);                  // no crossing: nothing to say
            winQ.resize(800);                   // one crossing: medium
            return until("medium", function () { return kq("bp").text() === "medium"; }).then(function () {
                appQ._send = orig;
                if (sent !== 1) throw new Error(sent + " bp frames for one crossing");
            });
        });
    }).then(function () {
        pass("Viewport: one frame per breakpoint crossing, none per resize step");

        appQ._ws.send(JSON.stringify({ t: "loc", href: new Array(3000).join("x") }));
        appQ._ws.send(JSON.stringify({ t: "bp", index: 99 }));
        return sleep(150);
    }).then(function () {
        clearTimeout(guard);
        print("ROUTE OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "resume" || mode === "grace") {
    var winS = new FakeWindow("/");
    var docS = new FakeDocument();
    var appS = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docS, root: docS.root,
                             window: winS, debounce: 5000, minDelay: 100, maxDelay: 200 });
    var ks = function (key) { return byKey(docS.root, key); };
    var titleS = function () { return ks("title").text(); };
    var key = "wui-session:" + WS_URL;
    var sid, oldInput, oldKeep, oldA, oldB, blurs = 0, hookLog = [];
    Wui.hook("keeper", {
        mounted: function () { hookLog.push("mounted"); },
        updated: function () { hookLog.push("updated"); },
        destroyed: function () { hookLog.push("destroyed"); }
    });
    var bounce = function (ms) {
        appS.close();
        return sleep(ms).then(function () {
            appS.open();
            return until("reopened", function () { return appS.status === "open"; });
        });
    };

    until("open", function () { return appS.status === "open"; }).then(function () {
        sid = winS.sessionStorage.getItem(key);
        if (!/^[0-9a-f]{32}$/.test(sid || "")) throw new Error("no session id stored: " + sid);
        ks("inc").dispatch("click");
        return until("clicks=1", function () { return titleS() === "clicks=1 draft=seed"; });
    }).then(function () {
        if (mode === "grace") {
            return bounce(1600).then(function () {
                if (titleS() !== "clicks=0 draft=seed") throw new Error("not a fresh instance: " + titleS());
                if (winS.sessionStorage.getItem(key) === sid) throw new Error("kept the expired id");
                pass("reconnect after the grace period: a fresh instance, a new id");
                clearTimeout(guard);
                print("GRACE OK");
                exit(0);
                return null;
            });
        }
        // A half-typed draft (still debounced), focused, caret mid-word.
        oldInput = ks("draft");
        oldKeep = ks("keep");
        oldA = ks("swap-a"); oldB = ks("swap-b");
        if (oldKeep.className !== "was") throw new Error("keep classes " + oldKeep.className);
        oldInput.focus();
        oldInput.addEventListener("blur", function () { blurs++; });
        oldInput.value = "half";
        oldInput.dispatch("input");
        oldInput.setSelectionRange(2, 2);
        return bounce(200).then(function () {
            return until("draft recovered", function () {
                return titleS() === "clicks=1 draft=half" && ks("draft").value === "half";
            });
        }).then(function () {
            var inp = ks("draft");
            // Adopt-and-patch: the re-dump is matched to the DOM by id — the
            // elements are the same objects, never moved, so focus never left.
            if (inp !== oldInput) throw new Error("the input was rebuilt, not adopted");
            if (blurs !== 0) throw new Error("the focused input was blurred " + blurs + "x");
            if (focusedEl !== inp) throw new Error("focus lost");
            if (inp.selectionStart !== 2) throw new Error("caret moved");
            if ((inp.listeners.input || []).length !== 1) throw new Error("listeners doubled on adopt");
            if (hookLog.join() !== "mounted") throw new Error("hook lifecycle across resume: " + hookLog.join());
            if (sheets(docS) !== "victim.css,shared.css,app.css") throw new Error("sheets after resume: " + sheets(docS));
            pass("resume: the SAME document (clicks=1), adopted in place — draft, focus, caret, hook, stylesheets untouched");

            // A server write while the tab is away beats the recovered draft.
            inp.value = "mine";
            inp.dispatch("input");                  // pending
            ks("later").dispatch("click");          // the server sets draft in 300 ms
            return sleep(50).then(function () { return bounce(600); });
        }).then(function () {
            return until("server value", function () {
                return ks("draft").value === "server" && titleS() === "clicks=1 draft=server";
            });
        }).then(function () {
            pass("a server write during the outage wins over the draft (epoch in the re-dump)");
            return until("swap patched", function () { return ks("swap-in") && hookLog.indexOf("updated") >= 0; });
        }).then(function () {
            if (ks("swap-out")) throw new Error("a node gone from the document was not swept");
            if (ks("keep") !== oldKeep || ks("keep").text() !== "kept, updated")
                throw new Error("the kept sibling was rebuilt or not patched");
            if (oldKeep.className !== "") throw new Error("a prop back at its default kept " + oldKeep.className);
            var sw = kids(ks("swap"));
            if (sw.map(function (e) { return e.attributes["data-k"]; }).join() !== "keep,swap-in,swap-b,swap-a")
                throw new Error("swap children order " + sw.map(function (e) { return e.attributes["data-k"]; }).join());
            if (sw[0] !== oldKeep || sw[2] !== oldB || sw[3] !== oldA) throw new Error("reordered rows were rebuilt");
            if (hookLog.join() !== "mounted,updated") throw new Error("hook lifecycle: " + hookLog.join());
            pass("changes made while away: gone node swept, new one inserted, rows reordered and a sibling patched — in place");

            // A duplicated tab carries the same id — while the original is
            // attached it gets its own instance.
            var winD = new FakeWindow("/");
            winD.sessionStorage.setItem(key, winS.sessionStorage.getItem(key));
            var docD = new FakeDocument();
            var appD = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docD, root: docD.root,
                                     window: winD });
            return until("dup open", function () { return appD.status === "open"; }).then(function () {
                if (byKey(docD.root, "title").text() !== "clicks=0 draft=seed")
                    throw new Error("a duplicated tab took over the session");
                if (titleS() !== "clicks=1 draft=server" || appS.status !== "open")
                    throw new Error("the original tab was disturbed");
                appD.close();
                pass("a duplicated tab (same id, original still attached) gets its own instance");
            });
        }).then(function () {
            clearTimeout(guard);
            print("RESUME OK");
            exit(0);
        });
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "broadcast") {
    var mk = function () {
        var d = new FakeDocument();
        var a = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: d, root: d.root,
                              window: new FakeWindow("/"), debounce: 40 });
        a.doc_ = d;
        a.k = function (key) { return byKey(d.root, key); };
        a.props = 0;
        var orig = a._frame;
        a._frame = function (f) { if (f.t === "prop") a.props++; return orig.call(this, f); };
        return a;
    };
    var A = mk(), B = mk();
    until("both open", function () { return A.status === "open" && B.status === "open"; }).then(function () {
        return until("viewers=2", function () {
            return A.k("viewers").text() === "viewers=2" && B.k("viewers").text() === "viewers=2";
        });
    }).then(function () {
        if (A.k("who").text() !== "principal=") throw new Error("principal in broadcast");
        pass("two viewers, one document: Page.viewers = 2 on both");
        A.k("inc").dispatch("click");
        return until("B sees A's click", function () { return B.k("title").text() === "clicks=1 draft=seed"; });
    }).then(function () {
        pass("a click on one viewer changes what the other sees");
        var inp = A.k("draft");
        inp.value = "shared";
        inp.dispatch("input");
        A.props = 0;
        return until("B gets A's typing", function () { return B.k("draft").value === "shared"; });
    }).then(function () {
        return sleep(100);
    }).then(function () {
        if (A.k("draft").value !== "shared") throw new Error("A's input clobbered");
        // A gets the TITLE update (draft is bound into it) but no echo of its own write.
        if (A.props !== 1) throw new Error("A got " + A.props + " prop frames, want 1 (title, no echo)");
        pass("one viewer's typing reaches the others, not echoed to itself");
        B.close();
        return until("viewers=1", function () { return A.k("viewers").text() === "viewers=1"; });
    }).then(function () {
        pass("a viewer leaving: viewers=1, the document lives on");
        clearTimeout(guard);
        print("BROADCAST OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "hold" || mode === "takeover") {
    var winH = new FakeWindow("/");
    if (mode === "takeover") winH.sessionStorage.setItem("wui-session:" + WS_URL, cookieArg);
    var docH = new FakeDocument();
    var appH = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docH, root: docH.root,
                             window: winH });
    var kh = function (key) { return byKey(docH.root, key); };
    until("open", function () { return appH.status === "open"; }).then(function () {
        if (mode === "takeover") {
            if (kh("title").text() !== "clicks=2 draft=seed") throw new Error("not resumed: " + kh("title").text());
            pass("a silent socket is taken over: the newcomer resumes the same document");
            clearTimeout(guard);
            print("TAKEOVER OK");
            exit(0);
            return null;
        }
        kh("inc").dispatch("click");
        kh("inc").dispatch("click");
        return until("clicks=2", function () { return kh("title").text() === "clicks=2 draft=seed"; })
            .then(function () {
                clearTimeout(guard);
                print("SID " + winH.sessionStorage.getItem("wui-session:" + WS_URL));
            });
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "claim") {
    // The socket of a page rendered elsewhere (curl, by the runner): resume
    // the session id argv[3] — taking it off the SSR budget (§9.13b).
    var winC = new FakeWindow("/");
    winC.sessionStorage.setItem("wui-session:" + WS_URL, cookieArg);
    var docC = new FakeDocument();
    var appC = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docC, root: docC.root,
                             window: winC });
    until("open", function () { return appC.status === "open"; }).then(function () {
        if (winC.sessionStorage.getItem("wui-session:" + WS_URL) !== cookieArg) throw new Error("not resumed");
        clearTimeout(guard);
        print("CLAIM OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "dashboard") {
    // examples/wui/dashboard.qml, per-tab: deep link, a row link (path mode),
    // a hostile pid, not-found, the keyed sparkline, Viewport, the notice.
    var winB = new FakeWindow("/processes", 1000);
    var docB = new FakeDocument();
    var appB = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docB, root: docB.root,
                             window: winB, debounce: 40 });
    var tag = function (t, under) {
        return all(under || docB.root, function (e) { return e.tagName === t; });
    };
    var shown = function (e) {
        for (; e && e !== docB.root; e = e.parentNode) if (e.style && e.style.display === "none") return false;
        return true;
    };
    var h2 = function () {
        var v = tag("H2").filter(shown);
        return v.length ? v[0].text() : "";
    };
    var go = function (path) { winB.history.pushState(null, "", path); winB.dispatch("popstate"); };
    var pid;

    until("process table", function () {
        return appB.status === "open" && tag("TBODY").length && kids(tag("TBODY")[0]).length > 0;
    }, 8000).then(function () {
        if (h2() !== "Top processes by memory") throw new Error("deep link landed on " + h2());
        var link = tag("A", tag("TBODY")[0])[0];
        pid = link.attributes.href.split("/").pop();
        var e = docB.root.dispatch("click", { target: link, button: 0 });
        if (!e.defaultPrevented) throw new Error("row link not intercepted");
        pass("deep link /processes: the table fills; a row link is a history entry");
        return until("detail", function () { return h2().indexOf(" · " + pid) > 0; });
    }).then(function () {
        if (winB.location.pathname !== "/proc/" + pid) throw new Error("location " + winB.location.pathname);
        pass("/proc/" + pid + ": " + h2());
        go("/proc/..");
        return until("hostile pid", function () { return h2() === "Process .. is gone"; });
    }).then(function () {
        pass("a non-numeric pid reads nothing");
        go("/nope");
        return until("not found", function () { return h2() === "Nothing at /nope"; });
    }).then(function () {
        pass("no route matches: not found");
        go("/");
        var spark = function () { return byClass(docB.root, "spark")[0]; };
        return until("two samples", function () { return spark() && kids(spark()).length >= 2; }, 5000)
            .then(function () {
                var first = kids(spark())[kids(spark()).length - 1];
                var n = kids(spark()).length;
                return until("one more", function () { return kids(spark()).length === n + 1; }, 3000)
                    .then(function () {
                        if (kids(spark()).indexOf(first) < 0) throw new Error("a tick rebuilt the bars");
                    });
            });
    }).then(function () {
        pass("overview: a sample adds one bar, existing bars stay");
        winB.resize(500);
        return until("narrow", function () { return !shown(byClass(docB.root, "spark")[0]); });
    }).then(function () {
        pass("narrow window: the sparkline leaves the tree's visible part");
        var input = tag("INPUT").filter(shown)[0];
        input.value = "<b>reboot</b> at 5";
        input.dispatch("input");
        input.dispatch("keydown", { key: "Enter" });
        return until("notice", function () {
            var n = byClass(docB.root, "notice")[0];
            return n && shown(n) && n.text().indexOf("<b>reboot</b> at 5") >= 0;
        });
    }).then(function () {
        var n = byClass(docB.root, "notice")[0];
        if (tag("B", n).length) throw new Error("viewer text became markup");
        pass("notice: viewer text inside html, escaped");
        // The chart card: a <canvas> whose samples travel as state.
        var cv = tag("CANVAS").filter(shown)[0];
        if (!cv) throw new Error("no canvas on the overview");
        var pts = JSON.parse(cv.attributes["data-points"] || "[]");
        if (pts.length < 2) throw new Error("canvas data-points: " + cv.attributes["data-points"]);
        pass("chart card: a canvas with data-points as state");
        // The kill confirm (§9.15a) — on pid 1, the guarded pid, so the OK
        // path kills nothing: it must be REFUSED.
        go("/proc/1");
        return until("pid 1 detail", function () { return h2().indexOf(" · 1") > 0; });
    }).then(function () {
        var outer = function () { return tag("BUTTON").filter(function (b) { return b.text().indexOf("Kill") === 0 || b.text().indexOf("kill pending") === 0; })[0]; };
        var inDlg = function (label) {
            return tag("BUTTON", tag("DIALOG")[0]).filter(function (b) { return b.text() === label; })[0];
        };
        var dlgOpen = function () { var d = tag("DIALOG")[0]; return d && ("open" in d.attributes); };
        if (!outer()) throw new Error("no Kill button on /proc/1");
        outer().dispatch("click");
        return until("dialog open", function () { return dlgOpen(); }).then(function () {
            if (outer().text() !== "kill pending…") throw new Error("button: " + outer().text());
            pass("Kill… -> showModal(): the dialog opens, the shared button locks");
            inDlg("Cancel").dispatch("click");
            return until("cancelled", function () { return !dlgOpen() && outer().text() === "Kill…"; });
        }).then(function () {
            pass("Cancel -> close() -> Dialog.closed: cleared on every close path");
            outer().dispatch("click");
            return until("reopened", function () { return dlgOpen(); });
        }).then(function () {
            inDlg("Kill").dispatch("click");
            return until("refused", function () {
                var nn = byClass(docB.root, "notice")[0];
                return !dlgOpen() && outer().text() === "Kill…"
                    && nn && shown(nn) && nn.text().indexOf("refused to kill pid 1") >= 0;
            });
        }).then(function () {
            pass("Kill on pid 1: guarded (pid 1 / self), notice set, dialog closed");
        });
    }).then(function () {
        clearTimeout(guard);
        print("DASHBOARD OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "hooks") {
    var doc = new FakeDocument();
    var log = [], insts = {};
    var kOf = function (el) { return el.attributes["data-k"]; };
    var has = function (line) { return log.indexOf(line) >= 0; };
    var countOf = function (line) { return log.filter(function (l) { return l === line; }).length; };
    // Registered BEFORE connecting, as a script listed in Page.scripts would be
    // by the time the dump arrives — except "late", registered mid-test.
    Wui.hook("probe", {
        mounted: function () {
            insts[kOf(this.el)] = this;
            log.push("mounted " + kOf(this.el) + " kids=" + kids(this.el).length);
        },
        updated: function () { log.push("updated " + kOf(this.el)); },
        destroyed: function () { log.push("destroyed " + kOf(this.el)); },
        received: function (name, data) {
            log.push("received " + kOf(this.el) + " " + name + " " + JSON.stringify(data));
        }
    });
    var app = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: doc, root: doc.root,
                            minDelay: 100, maxDelay: 200 });
    var k = function (key) { return byKey(doc.root, key); };
    var got = function () { return k("got").text(); };
    var srcs = function () {
        return doc.head.childNodes.filter(function (c) { return c.tagName === "SCRIPT"; })
            .map(function (c) { return c.attributes.src; });
    };

    until("mounted", function () {
        return app.status === "open" && has("mounted probe kids=0") && has("mounted list kids=1")
            && has("mounted doomed kids=0");
    }).then(function () {
        var sc = srcs();
        if (sc.filter(function (s) { return s === "hooks.js"; }).length !== 1)
            throw new Error("Page.scripts not loaded");
        if (sc.filter(function (s) { return s === "mod1.js"; }).length !== 1 || sc.indexOf("mod2.js") < 0)
            throw new Error("Element.scripts not loaded (or mod1.js twice): " + sc.join(","));
        if (countOf("mounted probe kids=0") !== 1) throw new Error("mounted twice: " + log.join(" | "));
        if (log.some(function (l) { return l.indexOf("updated") === 0; }))
            throw new Error("updated during the dump: " + log.join(" | "));
        if (log.some(function (l) { return l.indexOf("received doomed") === 0; }))
            throw new Error("a push made while the document was built reached the browser");
        if (app.nodes[Object.keys(app.nodes).filter(function (id) {
                return app.nodes[id].el === k("late"); })[0]].hook.inst)
            throw new Error("an unregistered hook was mounted");
        pass("Page.scripts; mounted once per hooked node after its children; no updated during the dump");

        if (insts.probe.emit("poked", { a: 1, s: "x" }) !== true) throw new Error("emit not sent");
        return until("emit handled", function () {
            return got() === 'got={"a":1,"s":"x"} bad=false' && k("probe").text() === "n=1" && has("updated probe");
        });
    }).then(function () {
        pass("emit -> declared signal handler; the prop change -> updated");
        k("grow").dispatch("click");
        return until("children updated", function () { return has("updated list") && kids(k("list")).length === 2; });
    }).then(function () {
        pass("a child inserted under a hooked node -> updated");
        k("ping").dispatch("click");
        return until("push", function () { return has('received probe ping {"list":[1,2],"n":1}'); });
    }).then(function () {
        pass("Element.push -> received(name, data)");
        Wui.hook("late", { mounted: function () { log.push("mounted " + kOf(this.el)); } });
        return until("late mount", function () { return has("mounted late"); });
    }).then(function () {
        pass("a hook registered after the dump mounts the nodes waiting for it");
        var old = insts.doomed;
        k("drop").dispatch("click");
        return until("destroyed", function () { return has("destroyed doomed") && !k("doomed"); }).then(function () {
            if (old.emit("poked", {}) !== false) throw new Error("a destroyed hook could still emit");
            k("drop").dispatch("click");
            return until("remounted + early push", function () {
                return countOf("mounted doomed kids=0") === 2 && has('received doomed hello {"early":true}');
            });
        });
    }).then(function () {
        var m = log.lastIndexOf("mounted doomed kids=0"), r = log.indexOf('received doomed hello {"early":true}');
        if (r < m) throw new Error("received before mounted: " + log.join(" | "));
        pass("removed -> destroyed (emit refused after); a push from a new delegate arrives after its mount");
        // §9.14: the element that named mod2.js leaves — the script stays.
        k("mods").dispatch("click");
        return until("mod element gone", function () { return kids(k("modbox")).length === 0; }).then(function () {
            var sc = srcs();
            if (sc.indexOf("mod1.js") < 0 || sc.indexOf("mod2.js") < 0)
                throw new Error("an unloaded script was dropped: " + sc.join(","));
            pass("Element.scripts: loaded once per src, kept after the naming element leaves");
        });
    }).then(function () {
        if (got().indexOf("bad=false") < 0) throw new Error(got());
        clearTimeout(guard);
        print("HOOKS OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "caps" || mode === "caps-bcast") {
    // Capability elements (plans/020-wui.md §9.12a): the real browser half
    // (lib/wui/web/capabilities.js) against a fake navigator, on
    // fixtures/wui-capabilities.qml.
    var vis = { visibilityState: "visible", listeners: {},
                addEventListener: function (t, fn) { (this.listeners[t] || (this.listeners[t] = [])).push(fn); },
                removeEventListener: function (t, fn) {
                    var l = this.listeners[t] || [], i = l.indexOf(fn);
                    if (i >= 0) l.splice(i, 1);
                } };
    var setVisible = function (v) {
        vis.visibilityState = v ? "visible" : "hidden";
        (vis.listeners.visibilitychange || []).slice().forEach(function (fn) { fn({}); });
    };
    var clipboard = [], nextWrite = null;          // "deny" | "hang" | null
    var activation = { isActive: false, hasBeenActive: false };
    var notAllowed = function () { var e = new Error("no"); e.name = "NotAllowedError"; return e; };
    // Notification: the constructor records, requestPermission answers nextPerm.
    var shown = [], lastNote = null, nextPerm = "granted";
    var FakeNotification = function (title, opts) {
        shown.push({ title: title, body: opts.body, tag: opts.tag || "" });
        this.close = function () {};
        lastNote = this;
    };
    FakeNotification.permission = "default";
    var asked = 0;
    FakeNotification.requestPermission = function () {
        asked++;
        if (activation.isActive) FakeNotification.permission = nextPerm;
        return Promise.resolve(FakeNotification.permission);
    };
    // Audio: play() wants sticky activation; finish() ends one playback.
    var audios = [], played = [];
    var FakeAudio = function () {
        this.attrs = {}; this.ls = {}; this.paused = true; this.ended = false;
        this.muted = false; this.volume = 1; this.loop = false; this.currentTime = 0;
        audios.push(this);
    };
    FakeAudio.prototype = {
        setAttribute: function (k, v) { this.attrs[k] = String(v); },
        getAttribute: function (k) { return k in this.attrs ? this.attrs[k] : null; },
        removeAttribute: function (k) { delete this.attrs[k]; },
        addEventListener: function (t, fn) { (this.ls[t] || (this.ls[t] = [])).push(fn); },
        fire: function (t) { (this.ls[t] || []).slice().forEach(function (fn) { fn({}); }); },
        play: function () {
            if (!activation.hasBeenActive) return Promise.reject(notAllowed());
            played.push({ src: this.attrs.src, muted: this.muted, volume: this.volume });
            this.paused = false; this.ended = false;
            this.fire("playing");
            return Promise.resolve();
        },
        pause: function () { if (this.paused) return; this.paused = true; this.fire("pause"); },
        finish: function () { this.paused = true; this.ended = true; this.fire("pause"); this.fire("ended"); }
    };
    // Geolocation: watches recorded; emitFix() feeds every watch.
    var watches = {}, nextWatch = 1, watchOpts = [], watchCalls = 0;
    var fix = function (lat, lon) {
        return { coords: { latitude: lat, longitude: lon, altitude: null, accuracy: 5,
                           altitudeAccuracy: null, speed: null, heading: null }, timestamp: Date.now() };
    };
    var emitFix = function (lat, lon) {
        Object.keys(watches).forEach(function (k) { watches[k].ok(fix(lat, lon)); });
    };
    var geolocation = {
        watchPosition: function (ok, err, o) {
            var id = nextWatch++;
            watchCalls++;
            watches[id] = { ok: ok, err: err };
            watchOpts.push(o);
            return id;
        },
        clearWatch: function (id) { delete watches[id]; },
        getCurrentPosition: function (ok) { setTimeout(function () { ok(fix(48.001, 2)); }, 0); }
    };
    var clickAnywhere = function () {
        (vis.listeners.click || []).slice().forEach(function (fn) { fn({}); });
    };
    var capWin = {
        Wui: Wui, document: vis, isSecureContext: true,
        Notification: FakeNotification, Audio: FakeAudio,
        navigator: {
            userActivation: activation,
            geolocation: geolocation,
            permissions: { query: function (d) {
                return d.name === "clipboard-write" ? Promise.resolve({ state: "granted" })
                                                    : Promise.reject(new TypeError("unknown name"));
            } },
            clipboard: { writeText: function (s) {
                var how = nextWrite;
                nextWrite = null;
                if (how === "deny") { var e = new Error("no"); e.name = "NotAllowedError"; return Promise.reject(e); }
                if (how === "hang") return new Promise(function () {});
                clipboard.push(s);
                return Promise.resolve();
            } }
        }
    };
    var capSrc = new QFile(__dirname + "/../../lib/wui/web/capabilities.js");
    if (!capSrc.open(QIODevice.ReadOnly)) fail("capabilities.js not found");
    new Function("window", String(capSrc.readAll()))(capWin);
    capSrc.close();

    var openApp = function () {
        var d = new FakeDocument();
        var a = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: d, root: d.root,
                              window: new FakeWindow("/"), minDelay: 100, maxDelay: 200 });
        return { app: a, k: function (key) { return byKey(d.root, key); } };
    };
    if (mode === "caps-bcast") {
        // Two viewers of one document; the fake clipboard is shared, so the
        // number of writes says how many browsers a call reached.
        var A = openApp(), B = openApp();
        var logOf = function () { return A.k("log").text().split("\n"); };
        var bHas = function (s) { return logOf().indexOf(s) >= 0; };
        until("both open", function () {
            return A.app.status === "open" && B.app.status === "open" && A.k("viewers").text() === "2";
        }).then(function () {
            A.k("mine").dispatch("click");
            return until("mine ok", function () { return bHas('mine ok {"chars":3}'); });
        }).then(function () {
            return sleep(150);
        }).then(function () {
            if (clipboard.join("|") !== "one") throw new Error("a click's call reached " + clipboard.length + " viewers");
            pass("a call inside a click handler goes to the clicker only");
            A.k("later").dispatch("click");
            return until("all ok", function () { return bHas('all ok {"chars":3}'); });
        }).then(function () {
            return until("both wrote", function () { return clipboard.join("|") === "one|all|all"; });
        }).then(function () {
            if (logOf().filter(function (l) { return l.indexOf("all ") === 0; }).length !== 1)
                throw new Error("settled twice: " + logOf().join(" / "));
            pass("a call from a Timer reaches every viewer, resolves once");
            nextWrite = "deny";
            B.k("mine").dispatch("click");
            return until("mine denied", function () { return logOf().some(function (l) { return l.indexOf("mine err") === 0; }); });
        }).then(function () {
            pass("a call to one viewer rejects on that viewer's failure alone");
            nextWrite = "hang";
            B.k("mine").dispatch("click");
            return sleep(200).then(function () { B.app.close(); });
        }).then(function () {
            return until("rejected on leave", function () {
                return bHas('mine err {"ok":false,"error":"disconnected","reason":"disconnected"}');
            }, 5000);
        }).then(function () {
            if (A.k("viewers").text() === "0") throw new Error("A left too");
            pass("a call to one viewer rejects when that viewer leaves, though another stays");
            if (A.k("pview").text() !== "unavailable/broadcast/false") throw new Error("pview " + A.k("pview").text());
            A.k("gps-once").dispatch("click");
            return until("gps refused", function () {
                return bHas('gps err {"ok":false,"error":"broadcast","reason":"broadcast"}');
            });
        }).then(function () {
            if (watchCalls !== 0) throw new Error("a broadcast PositionSource watched the position");
            pass("PositionSource on a broadcast page: unavailable / broadcast, update() rejected, never watched");
            clearTimeout(guard);
            print("CAPS-BCAST OK");
            exit(0);
        }).catch(function (e) { fail(String(e && e.message || e)); });
    } else {
    var c = openApp();
    var logHas = function (s) { return c.k("log").text().split("\n").indexOf(s) >= 0; };
    var view = function () { return c.k("view").text(); };

    until("granted", function () { return c.app.status === "open" && view() === "granted//true"; }).then(function () {
        pass("mounted: a secure context + permissions.query -> granted, available");
        c.k("copy").dispatch("click");
        return until("copied", function () { return logHas('copied {"chars":5,"ok":true}'); });
    }).then(function () {
        if (clipboard.join("|") !== "hello") throw new Error("clipboard: " + clipboard.join("|"));
        pass("copyOnClick: the parent's click writes the text in the browser; copied comes back");
        c.k("write").dispatch("click");
        return until("write ok", function () { return logHas('write ok {"chars":3}'); });
    }).then(function () {
        if (clipboard.join("|") !== "hello|abc") throw new Error("clipboard: " + clipboard.join("|"));
        pass("writeText(): a Promise, resolved by the browser's reply");
        if (!logHas("nview prompt//true")) throw new Error("Notification did not start at prompt: " + c.k("log").text());
        c.k("notify").dispatch("click");                 // no user activation: must not ask
        return until("show needs a click", function () {
            return logHas('show err {"ok":false,"error":"needs-gesture","reason":"needs-gesture"}');
        });
    }).then(function () {
        if (asked !== 0) throw new Error("show() asked for permission without a click");
        pass("show() before any grant, without a click: needs-gesture, and the browser is not asked");
        activation.isActive = true;
        c.k("allow").dispatch("click");
        return until("notification granted", function () { return logHas("nview granted//true"); });
    }).then(function () {
        activation.isActive = false;
        pass("Notification: prompt until asked; requestOnClick asks inside the click -> granted");
        c.k("notify").dispatch("click");
        return until("shown", function () { return logHas('show ok {"tag":"t1"}'); });
    }).then(function () {
        var n = shown[0] || {};
        if (shown.length !== 1 || n.title !== "T" || n.body !== "now" || n.tag !== "t1")
            throw new Error("shown: " + JSON.stringify(shown));
        lastNote.onclick();
        return until("activated", function () { return logHas('activated {"tag":"t1"}'); });
    }).then(function () {
        pass("show(options): a Promise; options override the properties; a click -> activated");
        if (!logHas("sview prompt//true")) throw new Error("SoundEffect did not start at prompt: " + c.k("log").text());
        c.k("play").dispatch("click");
        return until("play needs a click", function () {
            return logHas('play err {"ok":false,"error":"NotAllowedError","reason":"needs-gesture"}');
        });
    }).then(function () {
        activation.hasBeenActive = true;
        clickAnywhere();
        return until("unlocked", function () { return logHas("sview granted//true"); });
    }).then(function () {
        if (played.length !== 1 || !played[0].muted) throw new Error("unlock: " + JSON.stringify(played));
        if (logHas("playing true")) throw new Error("the unlock reported playing");
        pass("SoundEffect: needs-gesture before any click; the first click unlocks it, muted and silent");
        c.k("play").dispatch("click");
        return until("playing", function () { return logHas("play ok") && logHas("playing true"); });
    }).then(function () {
        var p = played[1] || {};
        if (p.src !== "beep.wav" || p.muted || p.volume !== 0.5) throw new Error("play: " + JSON.stringify(played));
        audios[0].finish();                         // loop 1 of 2: replays
        return sleep(100);
    }).then(function () {
        if (played.length !== 3 || logHas("playing false")) throw new Error("loops: " + JSON.stringify(played));
        audios[0].finish();
        return until("ended", function () { return logHas("playing false"); });
    }).then(function () {
        pass("play(): source / volume applied, loops: 2 plays twice, playing follows");
        c.k("play").dispatch("click");
        return sleep(150).then(function () {
            c.k("stop").dispatch("click");
            return until("stopped", function () {
                var l = c.k("log").text().split("\n");
                return l[l.length - 1] === "playing false" && l.filter(function (x) { return x === "playing true"; }).length === 2;
            });
        });
    }).then(function () {
        if (!audios[0].paused) throw new Error("stop() left it playing");
        pass("stop(): pauses, playing false");
        if (watchCalls !== 0) throw new Error("an inactive PositionSource watched");
        c.k("gps-on").dispatch("click");
        return until("watching", function () { return Object.keys(watches).length === 1; });
    }).then(function () {
        if (watchOpts[0].enableHighAccuracy !== true) throw new Error("watch options " + JSON.stringify(watchOpts[0]));
        emitFix(48, 2);
        return until("first fix", function () {
            return logHas("pos 48,2 acc 5 speed NaN t true") && logHas("pview granted//true");
        });
    }).then(function () {
        pass("PositionSource: watches only while active (high accuracy by default); a fix -> position, granted");
        emitFix(48.1, 2);
        emitFix(48.2, 2);
        return sleep(120);
    }).then(function () {
        if (logHas("pos 48.1,2 acc 5 speed NaN t true") || logHas("pos 48.2,2 acc 5 speed NaN t true"))
            throw new Error("updateInterval not honoured");
        return until("throttled fix", function () { return logHas("pos 48.2,2 acc 5 speed NaN t true"); });
    }).then(function () {
        return sleep(150);
    }).then(function () {
        if (logHas("pos 48.1,2 acc 5 speed NaN t true")) throw new Error("a superseded fix was sent");
        pass("updateInterval: fixes inside the interval collapse to the latest");
        c.k("gps-once").dispatch("click");
        return until("update", function () { return logHas("update ok 48.001 d=111"); });
    }).then(function () {
        pass("update(): a one-shot Promise with Qt's Position shape; coordinate.distanceTo()");
        Object.keys(watches).forEach(function (k) { watches[k].err({ code: 1 }); });
        return until("denied", function () { return logHas("pview denied/denied/false"); });
    }).then(function () {
        emitFix(48.3, 2);
        return until("granted again", function () { return c.k("log").text().split("\n").slice(-3).indexOf("pview granted//true") >= 0; });
    }).then(function () {
        pass("a PERMISSION_DENIED error -> denied / unavailable; a later fix -> granted again");
        c.k("gps-on").dispatch("click");
        return until("stopped watching", function () { return Object.keys(watches).length === 0; });
    }).then(function () {
        pass("active: false -> clearWatch");
        nextWrite = "deny";
        c.k("write").dispatch("click");
        return until("needs-gesture", function () {
            return logHas('write err {"ok":false,"error":"NotAllowedError","reason":"needs-gesture"}');
        });
    }).then(function () {
        if (view() !== "granted//true") throw new Error("a missing click changed the permission: " + view());
        pass("NotAllowedError without user activation -> reason needs-gesture, permission kept");
        setVisible(false);
        return until("hidden", function () { return view() === "granted/hidden/false"; });
    }).then(function () {
        setVisible(true);
        return until("visible", function () { return view() === "granted//true"; });
    }).then(function () {
        if (!logHas("nview granted//true") || logHas("nview granted/hidden/false") || logHas("sview granted/hidden/false"))
            throw new Error("Notification / SoundEffect went unavailable on a hidden page");
        if (!logHas("pview granted/hidden/false")) throw new Error("PositionSource did not report hidden");
        pass("a hidden page -> available false, reason hidden; visible again -> back (Notification, SoundEffect stay)");
        nextWrite = "hang";
        c.k("write").dispatch("click");
        return sleep(200).then(function () {
            c.app.close();
            setVisible(false);                     // reported while the socket is down: lost
            return sleep(300);
        }).then(function () {
            c.app.open();
            return until("resumed + re-reported", function () {
                return c.app.status === "open" && view() === "granted/hidden/false";
            });
        });
    }).then(function () {
        if (!logHas("view granted/disconnected/false")) throw new Error("no disconnected view: " + c.k("log").text());
        if (!logHas('write err {"ok":false,"error":"disconnected","reason":"disconnected"}'))
            throw new Error("the pending call was not rejected: " + c.k("log").text());
        pass("a drop: available false / disconnected, the pending call rejected; resumed() re-reports");
        setVisible(true);
        return until("visible after resume", function () { return view() === "granted//true"; });
    }).then(function () {
        // A plain-http page: no clipboard API at all.
        c.app.close();
        capWin.isSecureContext = false;
        c = openApp();
        return until("insecure", function () { return c.app.status === "open" && view() === "unavailable/insecure/false"; });
    }).then(function () {
        c.k("copy").dispatch("click");
        c.k("write").dispatch("click");
        return until("refused", function () {
            return logHas('copied {"error":"insecure","ok":false,"reason":"insecure"}')
                && logHas('write err {"ok":false,"error":"insecure","reason":"insecure"}');
        });
    }).then(function () {
        if (clipboard.length !== 2) throw new Error("an insecure page wrote the clipboard");
        pass("an insecure context -> unavailable / insecure; both forms refused in the browser");
        clearTimeout(guard);
        print("CAPS OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });
    }

} else if (mode === "hooks-hostile") {
    // Raw hook frames — what a hand-written client could send (rule 7).
    var ws = new Q.WebSocket();
    var frames = [], closedCode = -1;
    ws.message.connect(function (t) { frames.push(JSON.parse(t)); });
    ws.closed.connect(function (code) { closedCode = code; });
    function id(key) {
        var f = frames.filter(function (x) {
            return x.t === "ins" && x.props && x.props.attrs && x.props.attrs["data-k"] === key; })[0];
        return f ? f.id : -1;
    }
    function textOf(key) {
        var i = id(key), v = null;
        frames.forEach(function (f) {
            if (f.t === "ins" && f.id === i) v = f.props.text;
            if (f.t === "prop" && f.id === i && f.name === "text") v = f.value;
        });
        return v;
    }
    function raw(o) { ws.send(JSON.stringify(o)); }
    ws.open(WS_URL, {});

    until("dump", function () { return frames.some(function (f) { return f.t === "ready"; }); }).then(function () {
        var probe = id("probe");
        if (frames.filter(function (f) { return f.t === "ins" && f.id === probe; })[0].props.hook !== "probe")
            throw new Error("hook name not on the wire");
        raw({ t: "hook", id: id("plain"), name: "poked", data: 1 });          // node has no hook
        raw({ t: "hook", id: probe, name: "clicked", data: null });          // a schema event
        raw({ t: "hook", id: probe, name: "dummyChanged", data: null });     // a property NOTIFY
        raw({ t: "hook", id: probe, name: "childElementsChanged", data: null }); // C++ signal
        raw({ t: "hook", id: probe, name: "textChanged", data: null });      // C++ NOTIFY
        raw({ t: "hook", id: probe, name: "twoArgs", data: [1, 2] });        // not hook-shaped
        raw({ t: "hook", id: probe, name: "typed", data: "s" });             // typed parameter
        raw({ t: "hook", id: probe, name: "ignored", data: 1 });             // no handler
        raw({ t: "hook", id: probe, name: "nope", data: 1 });                // no such signal
        raw({ t: "hook", id: probe, name: "poked", data: { ok: [1, "two"] } }); // the good one
        return until("the good hook frame", function () {
            return textOf("got") === 'got={"ok":[1,"two"]} bad=false';
        });
    }).then(function () {
        pass("rule 7: only a declared, handled, var-shaped signal on a hooked node");
        for (var i = 0; i < 25; i++) raw({ t: "hook", id: id("plain"), name: "poked", data: 1 });
        return until("closed by policy", function () { return closedCode >= 0; });
    }).then(function () {
        if (closedCode !== 1008) throw new Error("close code " + closedCode);
        pass("repeated hook violations close the connection (1008)");
        clearTimeout(guard);
        print("HOOKS-HOSTILE OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "cli") {
    // CliWeb read path against fixtures/cli-web.qml (plans/done/024-cli-wui.md slice 2):
    // deep link, nav, table rows = print, bool tint classes, container index,
    // help pane, stale link, push (qobject NOTIFY), and the poll-storm check
    // (pollMs over an unchanged backend sends ZERO frames after the dump —
    // keyed Repeater identity + the sync core's value dedup).
    var docC = new FakeDocument();
    var winC = new FakeWindow("/#/net/interface");
    var appC = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docC, root: docC.root,
                             window: winC, debounce: 40 });
    var qc = function (c) { return byClass(docC.root, c)[0]; };
    var h2 = function () {
        return all(docC.root, function (e) { return e.tagName === "H2"; })[0].text();
    };
    var navHrefs = function () {
        return all(qc("cliweb-nav"), function (e) { return e.tagName === "A"; })
            .map(function (a) { return a.attributes.href; });
    };
    var onOff = function () {
        var cells = all(docC.root, function (e) {
            return e.tagName === "TD" && (hasClass(e, "on") || hasClass(e, "off"));
        });
        return cells.map(function (c) { return hasClass(c, "on") ? "on" : "off"; }).join(",");
    };

    until("deep-linked table", function () {
        var t = qc("cliweb-table");
        return t && /eth0/.test(t.text()) && /65536/.test(t.text());
    }).then(function () {
        if (h2() !== "/net/interface") throw new Error("deep link landed on " + h2());
        var txt = qc("cliweb-table").text();
        if (!/usb0/.test(txt) || !/127\.0\.0\.1/.test(txt)) throw new Error("rows: " + txt);
        pass("deep link #/net/interface: table rows = exec('print')");
        if (sheets(docC) !== "_qore/mod/CliWeb/cli.css") throw new Error("module stylesheet: " + sheets(docC));
        pass("CliView brings its own stylesheet (Element.styles -> /_qore/mod/CliWeb/)");

        var want = ["#/net", "#/net/interface", "#/net/link", "#/device", "#/device/system"];
        if (navHrefs().join(" ") !== want.join(" ")) throw new Error("nav: " + navHrefs().join(" "));
        var sel = byClass(qc("cliweb-nav"), "selected");
        if (sel.length !== 1 || sel[0].text() !== "interface")
            throw new Error("selected: " + sel.length);
        pass("nav: the whole tree as links, the current node selected");

        if (onOff() !== "on,off,on") throw new Error("bool cells: " + onOff());
        pass("bool cells: on/off classes (true/false), tint by CSS");

        var help = qc("cliweb-help");
        if (!help || !/mtu/.test(help.text()) || !/name/.test(help.text()))
            throw new Error("help pane");
        pass("help pane: the node's field list");
        return null;
    }).then(function () {
        // Poll storm: pollMs=200 in the fixture, nothing changing. Count EVERY
        // inbound frame for 700ms after the dump settled — want zero (the
        // fixture's push Timer fires at 1600ms, safely after this window).
        var frames = [];
        var orig = appC._frame;
        appC._frame = function (f) { frames.push(f); return orig.call(this, f); };
        return sleep(700).then(function () {
            appC._frame = orig;
            if (frames.length) throw new Error(frames.length + " frames during idle polls: " +
                                              JSON.stringify(frames.slice(0, 3)));
            pass("poll over an unchanged backend: ZERO frames after the dump");
        });
    }).then(function () {
        // Container: child links keep the URL as the navigation model.
        winC.followHash("#/net");
        return until("container view", function () {
            return h2() === "/net" &&
                   /interface/.test(qc("cliweb-children").text()) &&
                   /link/.test(qc("cliweb-children").text());
        });
    }).then(function () {
        // visible:false is an inline display:none (§9.4a): the resource pane
        // must HIDE on a container node, not keep drawing the stale table.
        if (qc("cliweb-tablepane").style.display !== "none")
            throw new Error("table pane still shown on a container");
        pass("container: child index of links, the table pane hidden");

        // Singleton + push: the qobject's load is written OUT-OF-BAND by the
        // fixture (Timer at 1600ms) — the cell must update with no user action.
        winC.followHash("#/device/system");
        return until("singleton table", function () {
            var t = qc("cliweb-table");
            // load=3 but .text() concatenates cells ("box-7" + "3" = "box-73"),
            // so assert the joined cell text, not a number-in-text regex.
            var cells = all(docC.root, function (e) { return e.tagName === "TD"; })
                .map(function (c) { return c.text(); });
            return t && cells.indexOf("box-7") >= 0 && cells.indexOf("3") >= 0;
        });
    }).then(function () {
        pass("singleton: one-row table");
        return until("push", function () {
            return all(docC.root, function (e) { return e.tagName === "TD"; })
                .some(function (c) { return c.text() === "9"; });
        }, 4000);
    }).then(function () {
        pass("push: a direct JS write updates the cell, no user action");

        // Stale deep link: said so, no table, no crash.
        winC.followHash("#/nope");
        return until("stale link", function () {
            return /no such node/.test(docC.root.text());
        });
    }).then(function () {
        pass("stale deep link: 'no such node', no table");
        clearTimeout(guard);
        print("CLI OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "cli-hostile") {
    // readOnly:true (principal "viewer") — the write controls must never be
    // CREATED (plans/done/024-cli-wui.md §2.4): a raw dump with zero button/input/
    // form/select/textarea nodes is the access check. Needs the login cookie
    // (argv[3]) + an Origin, like `login`.
    shimOrigin = "http://" + bind;
    shimCookie = cookieArg;
    var wsCH = new Q.WebSocket();
    var framesCH = [];
    wsCH.message.connect(function (t) { framesCH.push(JSON.parse(t)); });
    wsCH.open(WS_URL, { headers: { "Origin": shimOrigin, "Cookie": shimCookie } });

    until("dump", function () { return framesCH.some(function (f) { return f.t === "ready"; }); }).then(function () {
        var tags = {};
        framesCH.forEach(function (f) {
            if (f.t === "ins") tags[f.tag] = (tags[f.tag] || 0) + 1;
        });
        ["button", "input", "form", "select", "textarea"].forEach(function (t) {
            if (tags[t]) throw new Error("readOnly doc contains " + tags[t] + " <" + t + ">");
        });
        if (!tags["table"] || !tags["a"]) throw new Error("read view missing: " + JSON.stringify(tags));
        pass("readOnly viewer: full read view, zero write controls in the dump");

        // A forged click on an existing node: not listening -> ignored (§9.9b).
        var someId = framesCH.filter(function (f) { return f.t === "ins"; })[0].id;
        wsCH.send(JSON.stringify({ t: "ev", id: someId, name: "clicked", args: [] }));
        return sleep(300);
    }).then(function () {
        var closed = framesCH.some(function (f) { return f.t === "close"; });
        if (closed) throw new Error("connection closed by an ignored frame");
        pass("forged event on a non-listening node: ignored, connection alive");
        clearTimeout(guard);
        print("CLI-HOSTILE OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "cli-write") {
    // CliWeb write path against fixtures/cli-web.qml (plans/done/024-cli-wui.md slice 3):
    // dirty-only set (a concurrent push survives), field errors, add (+ a
    // required error), remove behind an inline confirm that survives a reorder
    // and hits exactly the clicked id, a forged "yes" with no confirm, a typed
    // verb form, a free-form verb's args line, export, a read-only backend's
    // controls left out (backend caps).
    var docW = new FakeDocument();
    var winW = new FakeWindow("/#/device/system");
    var appW = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docW, root: docW.root,
                             window: winW, debounce: 40 });
    var qw = function (c, under) { return byClass(under || docW.root, c)[0]; };
    var shownW = function (e) {
        for (; e && e !== docW.root; e = e.parentNode) if (e.style && e.style.display === "none") return false;
        return !!e;
    };
    var cellsOf = function (tr) {
        return kids(tr).filter(function (e) { return e.tagName === "TD" && !hasClass(e, "cliweb-actions"); })
            .map(function (c) { return c.text(); });
    };
    var rowsW = function () {
        var tb = all(docW.root, function (e) { return e.tagName === "TBODY"; })[0];
        return tb ? kids(tb) : [];
    };
    var rowNamed = function (n) { return rowsW().filter(function (tr) { return cellsOf(tr)[0] === n; })[0]; };
    var names = function () { return rowsW().map(function (tr) { return cellsOf(tr)[0]; }).join(","); };
    var form = function () { return qw("cliweb-form"); };
    var field = function (name) {
        return all(form(), function (e) {
            return (e.tagName === "INPUT" || e.tagName === "SELECT") && e.attributes.name === name;
        })[0];
    };
    var fieldErr = function (name) {
        var box = field(name).parentNode, s = qw("cliweb-fielderr", box);
        return s && shownW(s) ? s.text() : "";
    };
    var type = function (name, v) { var el = field(name); el.value = v; el.dispatch("input"); };
    var choose = function (name, v) { var el = field(name); el.value = v; el.dispatch("change"); };
    var click = function (c, under) { return qw(c, under).dispatch("click"); };
    var out = function () { var o = qw("cliweb-output"); return o && shownW(o) ? o.text() : ""; };
    var go = function (h) { winW.followHash(h); };

    until("singleton", function () {
        return appW.status === "open" && rowsW().length === 1 && cellsOf(rowsW()[0]).join() === "box-7,3";
    }).then(function () {
        // --- set on a singleton, dirty-only: open the form BEFORE the
        // fixture's push (load 3 -> 9 at 1600ms), submit only hostname after
        // it. Echoing the whole form would write load=3 back over the push.
        click("cliweb-edit");
        return until("form", function () { return form() && field("hostname") && field("hostname").value === "box-7"; });
    }).then(function () {
        if (field("load").value !== "3" || field("load").type !== "number") throw new Error("load pre-fill/type");
        pass("singleton edit: form pre-filled from the row, int -> number input");
        return until("push lands", function () { return cellsOf(rowsW()[0])[1] === "9"; }, 4000);
    }).then(function () {
        type("hostname", "box-8");
        click("cliweb-submit");
        return until("set applied", function () { return cellsOf(rowsW()[0]).join() === "box-8,9" && !form(); });
    }).then(function () {
        pass("set submits only the dirty field: a concurrent push (load=9) survives");

        // --- free-form verb: the args line
        var args = qw("cliweb-args");
        if (!shownW(args)) throw new Error("args line hidden for a free-form verb");
        args.value = "now force";
        args.dispatch("input");
        all(docW.root, function (e) { return e.attributes && e.attributes["data-verb"] === "reboot"; })[0].dispatch("click");
        return until("verb output", function () { return out() === "rebooting now force"; });
    }).then(function () {
        pass("free-form verb: button + args line -> envelope text in the output pane");

        go("#/net/interface");
        return until("interface", function () { return names() === "eth0,usb0,lo"; });
    }).then(function () {
        if (out() !== "") throw new Error("output pane survived navigation");
        // --- set on a resource row: field error, then fixed
        click("cliweb-rowedit", rowNamed("eth0"));
        return until("eth0 form", function () { return form() && field("name") && field("name").value === "eth0"; });
    }).then(function () {
        var addr = field("address");
        if (!addr.disabled || addr.value !== "10.0.0.4") throw new Error("readOnly field not shown disabled");
        if (field("kind").tagName !== "SELECT" || field("kind").value !== "ether") throw new Error("enum select");
        if (field("up").type !== "checkbox" || field("up").checked !== true) throw new Error("bool checkbox");
        if (all(field("kind"), function (e) { return e.tagName === "OPTION"; }).length !== 2)
            throw new Error("enum options");
        pass("row edit: string/enum/bool/int widgets, readOnly shown disabled");
        type("mtu", "100");
        click("cliweb-submit");
        return until("field error", function () { return /below min/.test(fieldErr("mtu")); });
    }).then(function () {
        if (!hasClass(field("mtu").parentNode, "invalid")) throw new Error("no invalid class");
        if (cellsOf(rowNamed("eth0"))[3] !== "1500") throw new Error("bad value written");
        pass("validation error renders on its field, nothing written");
        type("mtu", "9000");
        var up = field("up"); up.checked = false; up.dispatch("change");
        click("cliweb-submit");
        return until("eth0 updated", function () {
            var c = rowNamed("eth0") && cellsOf(rowNamed("eth0"));
            return c && c[3] === "9000" && c[2] === "false" && !form();
        });
    }).then(function () {
        pass("fixed + resubmitted: written by id, form closed");

        // --- add: required error, then a real row
        click("cliweb-add");
        return until("add form", function () { return form() && field("mtu") && field("mtu").value === "1500"; });
    }).then(function () {
        // value "" is the default (never sent); a real <select> then shows its
        // first option — which must be the blank one (no value attr, no text:
        // an option without a value attribute submits its text).
        var opt0 = all(field("kind"), function (e) { return e.tagName === "OPTION"; })[0];
        if (field("kind").value || opt0.attributes.value || opt0.text() !== "")
            throw new Error("unset enum not blank");
        click("cliweb-submit");
        return until("required", function () { return /required/.test(fieldErr("name")); });
    }).then(function () {
        type("name", "wlan0");
        choose("kind", "ether");
        click("cliweb-submit");
        return until("added", function () { return names() === "eth0,usb0,lo,wlan0" && !form(); });
    }).then(function () {
        if (cellsOf(rowNamed("wlan0")).join() !== "wlan0,ether,false,1500,")
            throw new Error("added row " + cellsOf(rowNamed("wlan0")).join());
        pass("add: required error on its field, then a row with the default applied");

        // --- a forged "yes" with no confirm step: nothing removed
        click("cliweb-yes", rowNamed("eth0"));
        return sleep(200);
    }).then(function () {
        if (names() !== "eth0,usb0,lo,wlan0") throw new Error("a forged yes removed: " + names());
        pass("forged yes (no confirm): ignored");

        // --- remove with confirm, list reordered underneath
        var usb = rowNamed("usb0");
        click("cliweb-remove", usb);
        return until("confirming", function () { return hasClass(usb, "confirming"); }).then(function () {
            if (!shownW(qw("cliweb-yes", usb)) || shownW(qw("cliweb-remove", usb)))
                throw new Error("confirm controls");
            all(docW.root, function (e) { return e.attributes && e.attributes["data-verb"] === "rotate"; })[0]
                .dispatch("click");
            return until("rotated", function () { return names() === "usb0,lo,wlan0,eth0"; });
        }).then(function () {
            if (rowNamed("usb0") !== usb || !hasClass(usb, "confirming"))
                throw new Error("the confirming row did not survive the reorder");
            click("cliweb-yes", usb);
            return until("removed", function () { return names() === "lo,wlan0,eth0"; });
        });
    }).then(function () {
        pass("remove: inline confirm survives a reorder, drops exactly the clicked id");

        // --- typed verb: a form, its own validation
        all(docW.root, function (e) { return e.attributes && e.attributes["data-verb"] === "ping"; })[0]
            .dispatch("click");
        return until("verb form", function () { return form() && field("count") && field("count").value === "3"; });
    }).then(function () {
        click("cliweb-submit");
        return until("host required", function () { return /required/.test(fieldErr("host")); });
    }).then(function () {
        type("host", "gw");
        click("cliweb-submit");
        return until("ping out", function () { return out() === "ping gw x3" && !form(); });
    }).then(function () {
        pass("typed verb: schema form, field error, envelope text out");

        click("cliweb-export");
        return until("export", function () { return /\/net\/interface add name=lo/.test(out()); });
    }).then(function () {
        if (/address=/.test(out())) throw new Error("export leaked a readOnly field");
        pass("export: the node's replay script in the output pane");

        // --- a read-only backend: the core's refusal on the form
        go("#/net/link");
        return until("link", function () { return names() === "enp0,enp1"; });
    }).then(function () {
        // cli.live declares caps {add,remove,update:false}: the controls are
        // not offered at all (verbs/export still are).
        ["cliweb-add", "cliweb-rowedit", "cliweb-remove", "cliweb-yes", "cliweb-actions"].forEach(function (c) {
            if (qw(c)) throw new Error("read-only backend offers ." + c);
        });
        if (!qw("cliweb-export")) throw new Error("export missing");
        // And a form that IS open is closed by cancel, untouched.
        go("#/net/interface");
        return until("interface again", function () { return qw("cliweb-add"); });
    }).then(function () {
        click("cliweb-add");
        return until("add form", function () { return form(); });
    }).then(function () {
        click("cliweb-cancel");
        return until("closed", function () { return !form(); });
    }).then(function () {
        pass("read-only backend (caps): no add/edit/remove created; cancel closes a form");
        clearTimeout(guard);
        print("CLI-WRITE OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "cli-admin") {
    // examples/wui/cli-admin.qml end to end: the shared admin-tree.js over
    // /proc (live), SQLite (sql) and AdminDevice (qobject) — deep link, a
    // user added through the form, removed through the confirm, a device set.
    var docA = new FakeDocument();
    var winA = new FakeWindow("/#/config/user");
    var appA = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docA, root: docA.root,
                             window: winA, debounce: 40 });
    var qa = function (c, under) { return byClass(under || docA.root, c)[0]; };
    var cellsA = function (tr) {
        return kids(tr).filter(function (e) { return e.tagName === "TD" && !hasClass(e, "cliweb-actions"); })
            .map(function (c) { return c.text(); });
    };
    var rowsA = function () {
        var tb = all(docA.root, function (e) { return e.tagName === "TBODY"; })[0];
        return tb ? kids(tb) : [];
    };
    var namesA = function () { return rowsA().map(function (tr) { return cellsA(tr)[0]; }).join(","); };
    var fieldA = function (name) {
        return all(qa("cliweb-form"), function (e) {
            return (e.tagName === "INPUT" || e.tagName === "SELECT") && e.attributes.name === name;
        })[0];
    };
    until("users", function () { return appA.status === "open" && namesA() === "root,ops,guest"; }, 5000).then(function () {
        if (docA.title !== "box-1 — admin") throw new Error("title " + docA.title);
        pass("deep link #/config/user: the SQLite rows");
        qa("cliweb-add").dispatch("click");
        return until("form", function () { return qa("cliweb-form") && fieldA("name"); });
    }).then(function () {
        if (fieldA("role").value !== "viewer" || fieldA("shell").value !== "/bin/sh") throw new Error("defaults not pre-filled");
        var n = fieldA("name"); n.value = "Bad Name"; n.dispatch("input");
        qa("cliweb-submit").dispatch("click");
        return until("validate", function () { var e = qa("cliweb-fielderr"); return e && /lowercase/.test(e.text()); });
    }).then(function () {
        var n = fieldA("name"); n.value = "alice"; n.dispatch("input");
        var r = fieldA("role"); r.value = "operator"; r.dispatch("change");
        qa("cliweb-submit").dispatch("click");
        return until("alice", function () { return namesA() === "root,ops,guest,alice" && !qa("cliweb-form"); });
    }).then(function () {
        var alice = rowsA()[3];
        if (cellsA(alice).join() !== "alice,operator,/bin/sh,enabled") throw new Error("row " + cellsA(alice).join());
        pass("add through the form: a schema validator's error, then a row in SQLite");
        qa("cliweb-remove", alice).dispatch("click");
        return until("confirm", function () { return hasClass(alice, "confirming"); }).then(function () {
            qa("cliweb-yes", alice).dispatch("click");
            return until("gone", function () { return namesA() === "root,ops,guest"; });
        });
    }).then(function () {
        pass("remove through the inline confirm");
        winA.followHash("#/config/device");
        return until("device", function () { return rowsA().length === 1 && cellsA(rowsA()[0]).join() === "box-1,true,60"; });
    }).then(function () {
        qa("cliweb-edit").dispatch("click");
        return until("device form", function () { return qa("cliweb-form") && fieldA("hostname"); });
    }).then(function () {
        var h = fieldA("hostname"); h.value = "box-2"; h.dispatch("input");
        qa("cliweb-submit").dispatch("click");
        return until("renamed", function () { return docA.title === "box-2 — admin" && cellsA(rowsA()[0])[0] === "box-2"; });
    }).then(function () {
        pass("qobject set: the cell AND the page title (bound to the object) follow");
        winA.followHash("#/system/status");
        return until("status", function () {
            return rowsA().length === 1 && /^\d+$/.test(cellsA(rowsA()[0])[0]) && Number(cellsA(rowsA()[0])[3]) > 0;
        });
    }).then(function () {
        pass("live /proc singleton");
        clearTimeout(guard);
        print("CLI-ADMIN OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "ssr") {
    // fixtures/wui-app.qml on a zero-config host (default grace).
    var pg1, docS, appS, winS, before = {}, linksBefore;
    var ks = function (key) { return byKey(docS.root, key); };
    fetchPage("/").then(function (r) {
        pg1 = cutPage(r.body);
        if (r.status !== 200) throw new Error("page status " + r.status);
        if (!pg1.boot || !pg1.boot.ssr || !/^[0-9a-f]{32}$/.test(pg1.boot.session || "") || !pg1.boot.state)
            throw new Error("no server render in the page: " + JSON.stringify(pg1.boot).slice(0, 200));
        if (pg1.veiled) throw new Error("a server-rendered page starts veiled");
        if (pg1.title !== "fixture") throw new Error("title " + pg1.title);
        if (pg1.links.join(",") !== "victim.css,shared.css,app.css") throw new Error("links " + pg1.links);
        docS = docFromPage(pg1);
        if (ks("title").text() !== "clicks=0 draft=seed") throw new Error("h1 " + ks("title").text());
        if (ks("draft").getAttribute("value") !== "seed") throw new Error("input value attr");
        if (ks("locked").getAttribute("disabled") !== "") throw new Error("disabled attr");
        if (ks("opt-blank").getAttribute("value") !== "" || ks("opt-text").getAttribute("value") !== null)
            throw new Error("server-rendered Option values");
        if (ks("tab0").getAttribute("tabindex") !== "0") throw new Error("server-rendered tabIndex 0");
        if (ks("shown").style.display !== "none" || ks("shown").className !== "note big") throw new Error("visible/classes");
        if (ks("entered").style.color !== "red") throw new Error("css");
        // `html` sanitized server-side too: the href-less <a>, no script.
        var rich = ks("rich");
        if (rich.text() !== "lead bold bad ok <3 abcchild") throw new Error("rich text " + JSON.stringify(rich.text()));
        var anchors = all(rich, function (e) { return e.tagName === "A"; });
        if (anchors.length !== 2 || anchors[0].getAttribute("href") !== null ||
            anchors[1].getAttribute("href") !== "https://example.com/?a=1&b=2")
            throw new Error("rich anchors");
        if (pg1.inner.indexOf("<script") >= 0 || pg1.inner.indexOf("onerror") >= 0) throw new Error("unsanitized markup");
        if (stamped(docS.root) < 20) throw new Error("data-wid stamps: " + stamped(docS.root));
        pass("the page request returns the document: text, attrs, props, css, classes, visible, sanitized html, <head> sheets, data-wid");

        ["inc", "draft", "rich", "title", "box"].forEach(function (k) { before[k] = ks(k); });
        linksBefore = docS.head.childNodes.slice();
        // Elements only: adjacent text nodes merge in parsed HTML, not when built.
        var richNodes = kids(rich).length;
        winS = new FakeWindow("/");
        appS = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docS, root: docS.root,
                             window: winS, boot: pg1.boot, debounce: 40, minDelay: 100, maxDelay: 200 });
        if (!appS.hydrated || appS.status !== "connecting") throw new Error("not hydrated: " + appS.status);
        for (var k in before) if (ks(k) !== before[k]) throw new Error("hydration replaced " + k);
        if (ks("title").childNodes.length !== 1) throw new Error("text duplicated: " + ks("title").childNodes.length);
        if (kids(rich).length !== richNodes || rich.text() !== "lead bold bad ok <3 abcchild")
            throw new Error("html markup doubled or lost: " + kids(rich).length + "/" + richNodes + " " + JSON.stringify(rich.text()));
        if (!ks("inc").listeners.click || ks("inert").listeners.click) throw new Error("listeners");
        if (docS.head.childNodes.length !== 3 || docS.head.childNodes.some(function (l, i) { return l !== linksBefore[i]; }))
            throw new Error("stylesheet links replaced: " + sheets(docS));
        pass("hydrated in place before any frame: same elements, no doubled text/markup, listeners, links kept");
        // The user types before the socket is up.
        before.draft.value = "typed";
        before.draft.dispatch("input");
        return until("open", function () { return appS.status === "open"; });
    }).then(function () {
        if (!appS._resumed || appS._sid !== pg1.boot.session) throw new Error("the socket did not resume the rendered session");
        for (var k in before) if (ks(k) !== before[k]) throw new Error("the first dump replaced " + k + " (not adopted)");
        if (docS.head.childNodes.some(function (l, i) { return l !== linksBefore[i]; })) throw new Error("links churned");
        if (appS.hydrated) throw new Error("still flagged hydrated after the dump");
        return until("the early draft reached the document",
                     function () { return ks("title").text() === "clicks=0 draft=typed"; });
    }).then(function () {
        pass("the socket resumes the rendered session and adopts it; a draft typed before it reaches the server");
        ks("inc").dispatch("click");
        return until("click", function () { return ks("title").text() === "clicks=1 draft=typed"; });
    }).then(function () {
        pass("interactive after the dump: click round trip");
        // Reload: leaving the page leaves the id in a cookie for its request.
        winS.dispatch("beforeunload");
        var want = "wui_resume" + pg1.boot.cookies + "=" + pg1.boot.session;
        if (String(docS.cookie || "").indexOf(want + ";") !== 0 || !/Max-Age=10/.test(docS.cookie))
            throw new Error("pagehide cookie: " + docS.cookie);
        appS.close();
        return fetchPage("/", { "Cookie": want });
    }).then(function (r) {
        var pg2 = cutPage(r.body);
        if (pg2.boot.session !== pg1.boot.session) throw new Error("a reload rendered another session");
        var d2 = docFromPage(pg2);
        if (byKey(d2.root, "title").text() !== "clicks=1 draft=typed") throw new Error("reload lost state: " + byKey(d2.root, "title").text());
        if (!/^wui_resume_\d+=; .*Max-Age=0/.test(r.setCookie)) throw new Error("cookie not spent: " + r.setCookie);
        pass("reload: the page request renders the tab's own session (state kept), the cookie is spent");
        return fetchPage("/");
    }).then(function (r) {
        var pg3 = cutPage(r.body);
        if (!pg3.boot.session || pg3.boot.session === pg1.boot.session) throw new Error("a new load reused a session");
        if (byKey(docFromPage(pg3).root, "title").text() !== "clicks=0 draft=seed") throw new Error("fresh state");
        pass("a page load without the cookie: a fresh instance");
        return fetchPage("/", { "Host": "evil.example:" + bind.split(":")[1] });
    }).then(function (r) {
        var pg4 = cutPage(r.body);
        if (pg4.inner !== "" || pg4.boot.session || pg4.boot.state || !pg4.veiled)
            throw new Error("a rebinding name got the document");
        pass("a request by a name this host does not trust gets the empty shell (DNS rebinding)");
        clearTimeout(guard);
        print("SSR OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "ssr-path") {
    // fixtures/wui-route-path.qml: a deep link renders its route, and the
    // breakpoint the tab reported last (wui_bp_<port>) its layout.
    var pgP, docP, appP, winP, framesP = [], seenP = {};
    var kp = function (key) { return byKey(docP.root, key); };
    fetchPage("/").then(function (r) {
        var suffix = cutPage(r.body).boot.cookies;
        return fetchPage("/todo/5?q=x", { "Cookie": "wui_bp" + suffix + "=0" });
    }).then(function (r) {
        pgP = cutPage(r.body);
        docP = docFromPage(pgP);
        if (kp("path").text() !== "/todo/5?q=x") throw new Error("path " + kp("path").text());
        if (!kp("todo") || kp("todo").text() !== "todo 5" || kp("home")) throw new Error("route not rendered");
        if (kp("bp").text() !== "narrow" || kp("wide-only").style.display !== "none") throw new Error("breakpoint " + kp("bp").text());
        pass("deep link: the route and the remembered breakpoint are server-rendered");
        ["todo", "bp", "wide-only", "main"].forEach(function (k) { seenP[k] = kp(k); });
        winP = new FakeWindow("/todo/5?q=x", 500);
        appP = new Wui.App({ url: WS_URL, WebSocket: BrowserWS, document: docP, root: docP.root,
                             window: winP, boot: pgP.boot });
        var orig = appP._frame;
        appP._frame = function (f) { framesP.push(f); return orig.call(this, f); };
        appP.open();
        return until("open", function () { return appP.status === "open"; });
    }).then(function () {
        for (var k in seenP) if (kp(k) !== seenP[k]) throw new Error("replaced " + k);
        if (!framesP.some(function (f) { return f.t === "env"; })) throw new Error("no env handshake");
        if (!/wui_bp_\d+=0;/.test(docP.cookie || "")) throw new Error("breakpoint not remembered: " + docP.cookie);
        pass("the env handshake agrees: every element adopted, the breakpoint cookie kept");
        // A different window than remembered: rendered narrow, patched wide.
        return fetchPage("/b", { "Cookie": "wui_bp" + pgP.boot.cookies + "=0" });
    }).then(function (r) {
        var pgW = cutPage(r.body), dW = docFromPage(pgW);
        if (!byKey(dW.root, "b") || byKey(dW.root, "bp").text() !== "narrow") throw new Error("second render");
        var winW = new FakeWindow("/b", 1200);
        var appW = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: dW, root: dW.root,
                                 window: winW, boot: pgW.boot });
        var bEl = byKey(dW.root, "b");
        return until("patched to wide", function () {
            return appW.status === "open" && byKey(dW.root, "bp").text() === "wide";
        }).then(function () {
            if (byKey(dW.root, "b") !== bEl) throw new Error("route element replaced");
            if (byKey(dW.root, "wide-only").style.display === "none") throw new Error("wide-only still hidden");
            pass("a window unlike the remembered one: rendered narrow, patched wide in place");
            clearTimeout(guard);
            print("SSR-PATH OK");
            exit(0);
        });
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "ssr-hash") {
    // fixtures/wui-route-hash.qml: the fragment never reaches a GET, so the
    // page renders from the tab's remembered location (wui_loc) — and when
    // the address bar disagrees with the guess, the veil holds until `env`.
    var pgH, docH, appH, winH, kh = function (key) { return byKey(docH.root, key); };
    fetchPage("/").then(function (r) {
        var suffix = cutPage(r.body).boot.cookies;
        return fetchPage("/", { "Cookie": "wui_loc" + suffix + "=" + encodeURIComponent("/#/todo/5") });
    }).then(function (r) {
        pgH = cutPage(r.body);
        docH = docFromPage(pgH);
        if (pgH.boot.loc !== "#/todo/5") throw new Error("boot.loc " + pgH.boot.loc);
        if (kh("path").text() !== "/todo/5") throw new Error("path " + kh("path").text());
        if (!kh("todo") || kh("todo").text() !== "todo 5" || kh("home")) throw new Error("route not rendered");
        pass("the remembered hash renders its route (boot.loc tells the browser what it got)");
        return fetchPage("/");
    }).then(function (r) {
        // No cookie: the default route, and a browser whose hash differs keeps
        // the veil — the render is a guess env will correct.
        var pg2 = cutPage(r.body), d2 = docFromPage(pg2);
        if (pg2.boot.loc !== "#/" || !byKey(d2.root, "home")) throw new Error("default route not rendered");
        winH = new FakeWindow("/#/todo/9");
        appH = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: d2, root: d2.root,
                             window: winH, boot: pg2.boot, debounce: 40 });
        if (appH.hydrated || appH.status !== "connecting") throw new Error("a stale render counts as hydrated");
        docH = d2; pgH = pg2;
        return until("open", function () { return appH.status === "open"; });
    }).then(function () {
        if (!kh("todo") || kh("todo").text() !== "todo 9" || kh("home"))
            throw new Error("env did not correct the route");
        var want = "wui_loc" + pgH.boot.cookies + "=" + encodeURIComponent("/#/todo/9") + ";";
        if (String(docH.cookie || "").indexOf(want) !== 0) throw new Error("loc not remembered: " + docH.cookie);
        pass("a differing address bar: veil held, env patched the route, the location remembered");
        clearTimeout(guard);
        print("SSR-HASH OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "ssr-broadcast") {
    var pgB, docB, appB, keepB = {};
    var kb = function (key) { return byKey(docB.root, key); };
    fetchPage("/").then(function (r) {
        pgB = cutPage(r.body);
        if (!pgB.boot.session || !pgB.boot.state) throw new Error("no render of the shared document");
        docB = docFromPage(pgB);
        ["title", "inc", "draft"].forEach(function (k) { keepB[k] = kb(k); });
        appB = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docB, root: docB.root,
                             boot: pgB.boot });
        return until("open", function () { return appB.status === "open"; });
    }).then(function () {
        if (!appB._resumed) throw new Error("not adopted");
        for (var k in keepB) if (kb(k) !== keepB[k]) throw new Error("replaced " + k);
        return fetchPage("/");
    }).then(function (r) {
        if (cutPage(r.body).boot.session !== pgB.boot.session) throw new Error("the shared document has one id");
        pass("broadcast: the shared document is server-rendered and adopted under its one id");
        clearTimeout(guard);
        print("SSR-BROADCAST OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "stall" || mode === "stall-load") {
    // plans/020-wui.md §9.6a's hazard, measured (fixtures/wui-stall.qml): every
    // tab's Session shares the server's one thread, so tab A's synchronous
    // handler holds tab B's round trip. A ping's RTT runs from the click to
    // the frame that applied its answer (wsTaps, so not quantized by polling).
    clearTimeout(guard);
    var clk = new QElapsedTimer();
    clk.start();
    var nowMs = function () { return clk.nsecsElapsed() / 1e6; };
    var tab = function () {
        var d = new FakeDocument();
        var a = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: d, root: d.root, debounce: 0 });
        return { doc: d, app: a, k: function (key) { return byKey(d.root, key); } };
    };
    var awaitFrame = function (what, pred, ms) {
        return new Promise(function (resolve, reject) {
            var timer = null, tap = null;
            var done = function () { clearTimeout(timer); var i = wsTaps.indexOf(tap); if (i >= 0) wsTaps.splice(i, 1); };
            timer = setTimeout(function () { done(); reject(new Error("never: " + what)); }, ms || 20000);
            tap = function () { if (pred()) { done(); resolve(nowMs()); } };
            wsTaps.push(tap);
        });
    };
    var ping = function (t) {
        var before = t.k("pings").text(), t0 = nowMs();
        t.k("ping").dispatch("click");
        return awaitFrame("ping answered", function () { return t.k("pings").text() !== before; })
            .then(function (t1) { return t1 - t0; });
    };
    var pings = function (t, n, out) {
        out = out || [];
        if (out.length >= n) return Promise.resolve(out);
        return ping(t).then(function (r) { out.push(r); return pings(t, n, out); });
    };
    var stats = function (xs) {
        var s = xs.slice().sort(function (a, b) { return a - b; });
        var q = function (p) { return s[Math.min(s.length - 1, Math.floor(p * s.length))]; };
        return { n: s.length, median: q(0.5), p95: q(0.95), max: s[s.length - 1] };
    };
    var fmt = function (x) { return x.toFixed(1); };
    var setInput = function (t, key, v) { var el = t.k(key); el.value = String(v); el.dispatch("input"); };
    // Start op on A, ping from B `lead` ms later; both answers awaited.
    var op = function (A, B, name, lead) {
        var before = A.k("last").text();
        A.k(name).dispatch("click");
        var serverMs = awaitFrame(name + " done", function () { return A.k("last").text() !== before; })
            .then(function () { return Number(/=(\d+)#/.exec(A.k("last").text())[1]); });
        var rtt = new Promise(function (r) { setTimeout(r, lead); }).then(function () { return ping(B); });
        return Promise.all([serverMs, rtt]);
    };
    var rowsArg = Number(argv[3]) || 100000;

    if (mode === "stall") {
        var A = tab(), B = tab(), base, results = {};
        var guardS = setTimeout(function () { fail("timeout in stall"); }, 60000);
        until("open", function () { return A.app.status === "open" && B.app.status === "open"; }, 5000).then(function () {
            setInput(A, "rows", rowsArg);
            return pings(B, 5);                                        // warm-up
        }).then(function () { return pings(B, 30); }).then(function (xs) {
            base = stats(xs);
            print("BASE ping rtt median=" + fmt(base.median) + "ms p95=" + fmt(base.p95) + "ms max=" + fmt(base.max) + "ms");
            var steps = [["busy", 100], ["busy", 500], ["sql-setup"], ["sql"], ["json"]];
            return steps.reduce(function (p, st) {
                return p.then(function () {
                    if (st[0] === "busy") setInput(A, "ms", st[1]);
                    return op(A, B, st[0], 20);
                }).then(function (r) {
                    var label = st[0] + (st[1] ? "(" + st[1] + "ms)" : "(" + rowsArg + " rows)");
                    results[label] = r;
                    print("STALL " + label + ": A blocked " + r[0] + "ms, B ping rtt " + fmt(r[1]) + "ms");
                });
            }, Promise.resolve());
        }).then(function () {
            if (base.median >= 50) throw new Error("idle ping median " + fmt(base.median) + "ms");
            var r = results["busy(500ms)"];
            // The characterization: B waits out A's handler. When sessions get
            // their own threads (§9.6a) this flips to "B stays near BASE".
            if (r[1] < 400) throw new Error("B not stalled by A's 500ms handler: " + fmt(r[1]) + "ms");
            pass("one thread: B's round trip waits out A's synchronous handler (" + fmt(r[1]) + "ms vs idle " + fmt(base.median) + "ms)");
            clearTimeout(guardS);
            print("STALL OK");
            exit(0);
        }).catch(function (e) { fail(String(e && e.message || e)); });
    } else {
        // Paced load: `tabs` tabs each ping `rate` times a second (under the
        // §9.9b per-connection limit, 100 frames/s) from wall-clock `startAt`
        // (epoch ms, so several client processes start together) for `secs`
        // s; prints raw RTTs for wui-stall-probe.sh to merge.
        var nTabs = Number(argv[3]) || 1, secs = Number(argv[4]) || 5;
        var startAt = Number(argv[5]) || Date.now() + 2000, rate = Number(argv[6]) || 50;
        var tabsL = [], all_ = [];
        for (var i = 0; i < nTabs; i++) tabsL.push(tab());
        var guardL = setTimeout(function () { fail("timeout in stall-load"); }, (secs + 60) * 1000);
        until("open", function () { return tabsL.every(function (t) { return t.app.status === "open"; }); }, 30000).then(function () {
            return Promise.all(tabsL.map(function (t) { return pings(t, 3); }));   // warm-up
        }).then(function () {
            return new Promise(function (r) { setTimeout(r, Math.max(0, startAt - Date.now())); });
        }).then(function () {
            var t0 = nowMs(), end = t0 + secs * 1000, period = 1000 / rate;
            var loop = function (t, next) {
                if (next >= end) return Promise.resolve();
                return new Promise(function (r) { setTimeout(r, Math.max(0, next - nowMs())); })
                    .then(function () { return ping(t); })
                    .then(function (r) { all_.push(r); return loop(t, Math.max(next + period, nowMs())); });
            };
            // Stagger the tabs across one period, as independent users would be.
            return Promise.all(tabsL.map(function (t, j) { return loop(t, t0 + period * j / tabsL.length); }));
        }).then(function () {
            print("RTTS " + all_.map(fmt).join(","));
            clearTimeout(guardL);
            exit(0);
        }).catch(function (e) { fail(String(e && e.message || e)); });
    }

} else if (mode === "vocab") {
    // fixtures/wui-vocab.qml (§9.19a).
    var SVG = "http://www.w3.org/2000/svg";
    var vdoc = new FakeDocument();
    var vapp = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: vdoc, root: vdoc.root,
                             window: new FakeWindow("/"), debounce: 40 });
    var v = function (key) { return byKey(vdoc.root, key); };
    var vstate = function () { return v("state").text(); };
    until("ready", function () { return vapp.status === "open" && v("state"); }).then(function () {
        ["svg", "ring", "arc", "label", "grad", "stop", "fo"].forEach(function (key) {
            if (v(key).namespaceURI !== SVG) throw new Error(key + " not SVG: " + v(key).namespaceURI);
        });
        if (v("inner").namespaceURI !== XHTML_NS) throw new Error("foreignObject child not HTML");
        if (v("grad").tagName !== "linearGradient") throw new Error("tag case " + v("grad").tagName);
        if (v("svg").getAttribute("viewBox") !== "0 0 100 100") throw new Error("viewBox " + JSON.stringify(v("svg").attributes));
        if (v("svg").getAttribute("class") !== "gauge" || v("svg").className !== "")
            throw new Error("svg class via setAttribute: " + v("svg").getAttribute("class"));
        if (v("ring").getAttribute("stroke-width") !== "3" || v("ring").getAttribute("r") !== "40")
            throw new Error("circle attrs " + JSON.stringify(v("ring").attributes));
        if (v("label").getAttribute("text-anchor") !== "middle" || v("label").text() !== "25%")
            throw new Error("text " + v("label").text());
        if (v("busy").value !== undefined) throw new Error("unset progress value must stay unset");
        if (v("prog").value !== 0.25 || v("prog").max !== 1) throw new Error("progress " + v("prog").value);
        if (v("meter").high !== 0.8 || v("fs").disabled !== true) throw new Error("meter/fieldset");
        pass("svg namespace, case, class, attrs; progress/meter/fieldset");
        v("bump").dispatch("click");
        return until("bound d", function () { return v("arc").getAttribute("d") === "M50 10 A40 40 0 0 1 70 50"; });
    }).then(function () {
        // The user opens the details: written back + toggled.
        var d = v("details");
        d.open = true;
        d.dispatch("toggle");
        return until("open written back", function () { return vstate() === "opened=true toggles=1"; });
    }).then(function () {
        pass("details open written back, toggled fired");
        return fetchPage("/");
    }).then(function (r) {
        var b = r.body;
        ["<svg ", 'viewBox="0 0 100 100"', 'stroke-width="3"', "</circle>", "<foreignobject", "<details "]
            .forEach(function (frag) {
                if (b.indexOf(frag) < 0) throw new Error("SSR lacks " + frag);
            });
        pass("svg + details in the first paint");
        print("VOCAB OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.stack || e)); });
} else if (mode === "dialog") {
    // fixtures/wui-dialog.qml under --broadcast (§9.15a). All assertions are
    // peer-local: the early modal is documented as an ACTION (a later peer
    // never sees it), and the click-answered modal is the clicker's only.
    var mkDlg = function () {
        var d = new FakeDocument();
        var a = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: d, root: d.root,
                              window: new FakeWindow("/"), debounce: 40 });
        a.k = function (key) { return byKey(d.root, key); };
        return a;
    };
    var A = mkDlg(), B = mkDlg();
    var isOpen = function (el) { return el && ("open" in el.attributes); };
    until("both open + early modal", function () {
        return A.status === "open" && B.status === "open" && isOpen(A.k("early"));
    }).then(function () {
        if (!isOpen(B.k("early")))
            pass("a pre-dump showModal() is an action: the FIRST peer gets it after its ins, a later peer never does");
        else
            throw new Error("B saw A's early modal — it leaked as state");
        if (isOpen(A.k("confirm")) || isOpen(B.k("confirm"))) throw new Error("confirm open before any click");
        pass("the confirm starts closed on both");

        A.k("open").dispatch("click");
        return until("A's modal", function () { return isOpen(A.k("confirm")); });
    }).then(function () {
        return sleep(120);
    }).then(function () {
        if (isOpen(B.k("confirm"))) throw new Error("the click-answered modal reached the other viewer");
        pass("showModal() in answer to A's click opens on A only");
        A.k("cancel").dispatch("click");
        return until("closed via close()", function () {
            return !isOpen(A.k("confirm")) && A.k("state").text() === "state=closed cancels=0"
                && B.k("state").text() === "state=closed cancels=0";
        });
    }).then(function () {
        pass("close() -> the close event -> Dialog.closed; the shared state sees it");

        A.k("open").dispatch("click");
        return until("reopened", function () { return isOpen(A.k("confirm")); });
    }).then(function () {
        // Escape, as a browser plays it: cancel first, then close.
        A.k("confirm").dispatch("cancel");
        return until("cancel relayed", function () { return A.k("state").text() === "state=closed cancels=1"; });
    }).then(function () {
        A.k("confirm").close();
        return until("closed after Escape", function () {
            return !isOpen(A.k("confirm")) && A.k("state").text() === "state=closed cancels=1";
        });
    }).then(function () {
        pass("Escape: cancel (informational) then close (the truth)");

        A.k("open").dispatch("click");
        return until("reopened again", function () { return isOpen(A.k("confirm")); });
    }).then(function () {
        A.k("ok").dispatch("click");
        return until("confirmed", function () {
            return !isOpen(A.k("confirm")) && A.k("state").text() === "state=done cancels=1";
        });
    }).then(function () {
        if (!A.k("abuse") || isOpen(A.k("abuse")) || B.status !== "open")
            throw new Error("showModal() on a non-dialog broke something");
        pass("OK path; showModal() on a non-dialog: refused, everything alive");
        clearTimeout(guard);
        print("DIALOG OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "peerroute") {
    // fixtures/wui-peerroute.qml under --broadcast (§9.18a): every viewer has
    // its own location; the registry holds the union, each peer's stream is a
    // projection of it. All assertions peer-local or cross-checked on both
    // sides — the union itself is server state nobody can see directly.
    var mkPeer = function (path) {
        var d = new FakeDocument();
        var w = new FakeWindow(path);
        var a = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: d, root: d.root,
                              window: w, debounce: 40 });
        a.doc = d;
        a.win = w;
        a.k = function (key) { return byKey(d.root, key); };
        a.ids = function () { return Object.keys(a.nodes).map(Number).sort(function (x, y) { return x - y; }); };
        return a;
    };
    var idOf = function (app, key) {
        var ids = Object.keys(app.nodes);
        for (var i = 0; i < ids.length; i++) {
            var nd = app.nodes[ids[i]];
            if (nd && nd.el && nd.el.attributes && nd.el.attributes["data-k"] === key)
                return Number(ids[i]);
        }
        return -1;
    };
    var A = mkPeer("/"), B = mkPeer("/other"), C = null;
    until("both open, each on its own route", function () {
        return A.status === "open" && B.status === "open"
            && A.k("home") && B.k("other") && B.k("chrome");
    }).then(function () {
        if (A.k("other") || A.k("item")) throw new Error("A sees /other's nodes");
        if (B.k("home") || B.k("item")) throw new Error("B sees /'s nodes");
        if (!A.k("chrome")) throw new Error("shared chrome missing from A");
        pass("two viewers: each sees only its own route's subtree, both the shared chrome");

        var bIds = B.ids();
        A.win.history.pushState(null, "", "/item/7");
        A.win.dispatch("popstate");
        return until("A moved", function () { return A.k("item") && !A.k("home"); })
            .then(function () {
                if (A.k("item").text().indexOf("item 7") !== 0) throw new Error("params: " + A.k("item").text());
                if (JSON.stringify(B.ids()) !== JSON.stringify(bIds))
                    throw new Error("B's node set moved with A's navigation");
                pass("A navigates to /item/7: A's view swaps, B's node set is untouched");
                return bIds;
            });
    }).then(function (bIds) {
        // A tick inside a route reaches the viewers of that route only.
        var aItem = function () { return A.k("item") ? A.k("item").text() : ""; };
        var bOther = function () { return B.k("other") ? B.k("other").text() : ""; };
        var ai = aItem(), bo = bOther();
        return until("ticks", function () { return aItem() !== ai && bOther() !== bo; })
            .then(function () {
                if (A.k("other")) throw new Error("a /other node reached A");
                if (B.k("item") || B.k("home")) throw new Error("an /item node reached B");
                pass("a tick inside a route reaches that route's viewers only (A /item, B /other)");
                return bIds;
            });
    }).then(function (bIds) {
        // The keyed Repeater's reorder inside B's route: an `mv` with B's index.
        var rowParent = B.k("row-2").parentNode;
        var oneBefore = B.k("row-1");
        B.k("shuffle").dispatch("click");
        return until("shuffled", function () {
            var ks = kids(rowParent).map(function (e) { return e.attributes["data-k"]; });
            return ks.join(",") === "row-2,row-3,row-1";
        }).then(function () {
            if (B.k("row-1") !== oneBefore) throw new Error("the reorder rebuilt a row");
            pass("a keyed reorder inside a route: mv per peer, DOM node identity kept");
            return bIds;
        });
    }).then(function (bIds) {
        // A forged write for a node only B holds: outside A's view, refused.
        var target = idOf(B, "other");
        if (target < 0) throw new Error("no /other node id on B's side");
        A._send({ t: "set", id: target, name: "text", value: "pwned" });
        return sleep(200);
    }).then(function () {
        if (B.k("other").text().indexOf("pwned") >= 0) throw new Error("the cross-view write landed");
        if (A.status !== "open" || B.status !== "open") throw new Error("a refused view violation closed a peer");
        pass("a frame for a node outside the peer's view: refused (rule 1, §9.18a)");

        // bp without a Viewport: still just a violation, not a close.
        A._send({ t: "bp", index: 0 });
        return sleep(150);
    }).then(function () {
        if (A.status !== "open") throw new Error("bp closed the connection");
        pass("bp without a Viewport: ignored, the peer lives on");

        // The document's own navigation moves EVERYONE.
        A.k("allToItem").dispatch("click");
        return until("everyone moved", function () {
            return A.win.location.pathname === "/item/9" && B.win.location.pathname === "/item/9"
                && A.k("item") && B.k("item");
        });
    }).then(function () {
        if (A.k("home") || B.k("home")) throw new Error("the old route lingered");
        pass("router.navigate(): the document moves every viewer, views re-project");

        // A newcomer arrives on /other: its env location picks its own view —
        // no nav-replace dragging it to the document's /item/9.
        C = mkPeer("/other");
        return until("C open on its own route", function () {
            return C.status === "open" && C.k("other") && C.k("chrome");
        });
    }).then(function () {
        if (C.win.location.pathname !== "/other")
            throw new Error("a nav-replace moved the newcomer: " + C.win.location.pathname);
        if (C.k("item") || C.k("home")) throw new Error("the newcomer got the document's route");
        pass("a newcomer's env location picks its own view — no nav-replace, a filtered dump");
        clearTimeout(guard);
        print("PEERROUTE OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "render") {
    // Any document: connect, wait for the first dump, print the page's text.
    var docR = new FakeDocument();
    var appR = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docR, root: docR.root });
    until("open", function () { return appR.status === "open"; }).then(function () {
        clearTimeout(guard);
        print("TITLE " + docR.title);
        print("TEXT " + docR.root.text());
        print("RENDER OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "login") {
    shimOrigin = "http://" + bind;
    var docL = new FakeDocument();
    var appL = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docL, root: docL.root,
                             minDelay: 100, maxDelay: 200 });
    until("unauthorized", function () { return appL.status === "unauthorized"; }).then(function () {
        if (byKey(docL.root, "who")) throw new Error("rendered without a session");
        pass("no cookie: refused upgrade -> probe -> unauthorized, nothing rendered");
        shimCookie = cookieArg;
        appL.open();
        return until("open", function () { return appL.status === "open"; });
    }).then(function () {
        var who = byKey(docL.root, "who").text();
        if (who !== "principal=ops") throw new Error("who: " + who);
        pass("session cookie -> Page.principal = ops");
        clearTimeout(guard);
        print("LOGIN OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "devhome") {
    // The local Device back (--device, plans/027-wui-local-home §2/§4): the app's
    // `import Device` proxies bridged in-process to fixtures/devhome.qml — state
    // mirrored live, a method call's Promise, a device signal forwarded.
    var docD = new FakeDocument();
    var appD = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docD, root: docD.root });
    var page = function () { return docD.root.text(); };
    var has = function (s) { return page().indexOf(s) >= 0; };
    var cpu0 = null;
    until("ready", function () { return appD.status === "open"; }).then(function () {
        if (!has("link: connected")) throw new Error("Remote.connected not true: " + page());
        if (!has("desc: synthetic device (local back)")) throw new Error("state not bridged: " + page());
        if (has("_secret") || has("private")) throw new Error("a _-prefixed member leaked");
        cpu0 = (page().match(/cpu: ([0-9.]+)/) || [])[1];
        pass("first dump: Remote.connected, bridged state");
        return until("cpu ramps", function () {
            var c = (page().match(/cpu: ([0-9.]+)/) || [])[1];
            return c && c !== cpu0;
        });
    }).then(function () {
        pass("live state: a device-side write reaches the proxy");
        byKey(docD.root, "toggle").dispatch("click");
        return until("call resolves", function () { return has("call: toggleLed() -> true"); });
    }).then(function () {
        if (!has("led: ON")) throw new Error("method side effect not mirrored: " + page());
        pass("method call: Promise resolved, side effect mirrored");
        return until("alarm signal", function () { return has("alarm: ALARM: 80°C"); }, 10000);
    }).then(function () {
        pass("signal: the device's temperatureAlarm reached the app handler");
        clearTimeout(guard);
        print("DEVHOME OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "floor") {
    // The host's language-floor check (docs/wui/spec.md §3.2): connect once so
    // a document instance loads. The assertion is the SERVER's log — the
    // runner greps it for the warning on the out-of-floor script and the
    // absence of one for the in-floor script. The client only proves the
    // connection came up and the document still serves.
    var docF = new FakeDocument();
    var appF = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docF, root: docF.root });
    until("ready", function () { return appF.status === "open"; }).then(function () {
        if (!docF.title) throw new Error("no document");
        pass("connected; floor warnings are in the server log");
        clearTimeout(guard);
        print("FLOOR OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else {
    print("usage: wui-dom-check.js dom|hostile|list|todo|route|path|resume|grace|broadcast|hold|takeover|claim|dialog|peerroute|dashboard|cli|cli-write|cli-admin|cli-hostile|ssr|ssr-path|ssr-broadcast|stall|stall-load|render|login|floor|devhome <host:port> [cookie]");
    exit(2);
}
