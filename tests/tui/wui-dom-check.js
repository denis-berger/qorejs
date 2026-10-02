// requires: httpserver
// The Wui browser patcher (lib/web/wui.js) driven INSIDE qorejs against a
// minimal fake DOM — plans/wui.md §11.4 tier 1. The patcher is the real file a
// browser loads from /_qore/wui.js; only `document` and `WebSocket` are
// stand-ins. Driven by test-wui-rung1.sh, which owns the --serve-web server.
//
//   qorejs wui-dom-check.js dom <host:port>       the patcher end to end
//   qorejs wui-dom-check.js hostile <host:port>   raw frames vs the §9.9b whitelist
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
Elem.prototype.dispatch = function (type, init) {
    var e = { type: type, defaultPrevented: false,
              preventDefault: function () { this.defaultPrevented = true; } };
    for (var k in (init || {})) e[k] = init[k];
    (this.listeners[type] || []).slice().forEach(function (fn) { fn(e); });
    return e;
};
Elem.prototype.text = function () {
    return this.childNodes.map(function (c) { return c.nodeType === 3 ? c.data : c.text(); }).join("");
};
function FakeDocument() {
    this.title = "";
    this.head = new Elem("head");
    this.body = new Elem("body");
    this.root = new Elem("div");
    this.body.appendChild(this.root);
}
FakeDocument.prototype.createElement = function (t) { return new Elem(t); };
FakeDocument.prototype.createTextNode = function (d) { return new Text(d); };
FakeDocument.prototype.getElementById = function () { return this.root; };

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
    ws.message.connect(function (t) { if (self.onmessage) self.onmessage({ data: t }); });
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

// -----------------------------------------------------------------------------
if (mode === "dom") {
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
        if (doc.head.childNodes.length !== 1 || doc.head.childNodes[0].attributes.href !== "app.css")
            throw new Error("stylesheet link");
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
        pass("first dump: tree, text, attrs, props, enum, css, classes, visible, listeners");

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

        // --- a node the server destroys --------------------------------------
        k("kill").dispatch("click");
        return until("victim removed", function () {
            return !k("victim") && k("box").childNodes.length === 1 && k("box").text() === "survivor";
        });
    }).then(function () {
        pass("server-side destroy -> rm");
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

} else {
    print("usage: wui-dom-check.js dom|hostile|render|login <host:port> [cookie]");
    exit(2);
}
