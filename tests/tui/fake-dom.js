// A fake DOM for lib/web/wui.js under V4: just what the patcher touches, and as far
// as it matters there, what a browser does by itself. Used by wui-dom-check.js
// (a real server) and ../test-wui-client.js (none).

function Text(data) { this.nodeType = 3; this.data = data; this.parentNode = null; }
function Elem(tag) {
    this.nodeType = 1;
    this.tagName = tag.toUpperCase();
    this.childNodes = [];
    this.parentNode = null;
    this.attributes = {};
    this.style = new Style();
    this.className = "";
    this.listeners = {};
    if (this.tagName === "INPUT" || this.tagName === "TEXTAREA") this.value = "";
}
// A custom property goes in through its own setter, like in a browser: a plain
// assignment of one is seen in no test.
function Style() {}
Object.defineProperty(Style.prototype, "setProperty", { value: function (k, v) {
    if (v === "") delete this[k]; else this[k] = v;
} });
Object.defineProperty(Elem.prototype, "firstChild", {
    get: function () { return this.childNodes[0] || null; }
});
Elem.prototype.insertBefore = function (n, ref) {
    if (n.parentNode) n.parentNode.removeChild(n);
    var i = ref ? this.childNodes.indexOf(ref) : -1;
    if (i < 0) this.childNodes.push(n); else this.childNodes.splice(i, 0, n);
    n.parentNode = this;
    choose(this);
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
    choose(this);
    return n;
};
Elem.prototype.setAttribute = function (k, v) {
    if (/[\s"'<>\/=]/.test(k)) throw new Error("InvalidCharacterError: '" + k + "'");
    this.attributes[k] = String(v);
    if (this.tagName === "INPUT" && /^(type|name|min|max|step)$/.test(k)) reflect(this, k, String(v));
};
// These attributes of an <input> are properties as well, and the browser fits the
// value into the scale again.
function reflect(el, k, v) {
    el[k] = v;
    el.value = el.value;
}
Elem.prototype.removeAttribute = function (k) {
    delete this.attributes[k];
    if (this.tagName === "INPUT" && /^(type|name|min|max|step)$/.test(k)) reflect(this, k, "");
    if (k === "style") this.style = new Style();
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
// The same, on its way up from this element, with the `target` a browser gives. For
// a click also what the browser itself does with it: tick a checkbox or a radio
// button before the handlers see it, take that back when one of them cancels.
Elem.prototype.fire = function (type, init) {
    var e = { type: type, target: this, defaultPrevented: false,
              preventDefault: function () { this.defaultPrevented = true; } };
    for (var k in (init || {})) e[k] = init[k];
    var tick = type === "click" && this.tagName === "INPUT" && (this.type === "checkbox" || this.type === "radio");
    var self = this, was = !!this.checked, off = [];
    if (tick) {
        if (this.type === "radio") off = all(top(this), function (el) {
            return el !== self && el.type === "radio" && el.name === self.name && el.checked;
        });
        off.forEach(function (el) { el.checked = false; });
        this.checked = this.type === "radio" || !was;
    }
    for (var at = this; at; at = at.parentNode)
        ((at.listeners || {})[type] || []).slice().forEach(function (fn) { fn(e); });
    if (tick && e.defaultPrevented) {
        this.checked = was;
        off.forEach(function (el) { el.checked = true; });
    } else if (tick && !!this.checked !== was) {
        this.fire("input");
        this.fire("change");
    }
    return e;
};
function top(el) { while (el.parentNode) el = el.parentNode; return el; }
Elem.prototype.contains = function (n) {
    for (; n; n = n.parentNode) if (n === this) return true;
    return false;
};

// <select>: it shows the value of its chosen <option>, falls back to the first one
// when that goes away, and shows nothing for a value no option has.
function options(el) { return all(el, function (e) { return e.tagName === "OPTION"; }); }
function valueOf(o) { return o.value !== undefined ? o.value : "value" in o.attributes ? o.attributes.value : o.text(); }
function choose(el) {
    while (el && el.tagName !== "SELECT") el = el.parentNode;
    if (!el) return;
    var list = options(el);
    if (list.indexOf(el.chosen) < 0) el.chosen = list[0] || null;
}
Object.defineProperty(Elem.prototype, "value", {
    get: function () {
        return this.tagName !== "SELECT" ? this._value : this.chosen ? valueOf(this.chosen) : "";
    },
    set: function (v) {
        if (this.type === "range" && this.tagName === "INPUT") {       // fitted into the scale
            v = Math.round(Number(v) / (this.step || 1)) * (this.step || 1);
            v = String(Math.max(Number(this.min || 0), Math.min(Number(this.max || 100), v)));
        }
        if (this.tagName !== "SELECT") { this._value = v; return; }
        this.chosen = options(this).filter(function (o) { return valueOf(o) === String(v); })[0] || null;
    }
});
Object.defineProperty(Elem.prototype, "defaultValue", { get: function () {
    return this.tagName === "INPUT" ? this.getAttribute("value") || "" : this.tagName === "TEXTAREA" ? this.text() : undefined;
} });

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
// A window that has lost the focused element (a test's reset).
function blurAll() { focusedEl = null; }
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
    this.listeners = {};
    this.visibilityState = "visible";
}
FakeDocument.prototype.addEventListener = function (t, fn) {
    (this.listeners[t] || (this.listeners[t] = [])).push(fn);
};
FakeDocument.prototype.setVisible = function (on) {
    this.visibilityState = on ? "visible" : "hidden";
    (this.listeners.visibilitychange || []).slice().forEach(function (fn) { fn({}); });
};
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
                  addEventListener: function (t, fn) { this.fns.push(fn); },
                  removeEventListener: function (t, fn) { this.fns = this.fns.filter(function (f) { return f !== fn; }); } };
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

module.exports = { Elem: Elem, Text: Text, FakeDocument: FakeDocument, FakeWindow: FakeWindow,
                   XHTML_NS: XHTML_NS, focused: function () { return focusedEl; }, blurAll: blurAll,
                   hasClass: hasClass, all: all, byClass: byClass, kids: kids, byKey: byKey };
