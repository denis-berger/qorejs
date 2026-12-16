// capabilities.js — the browser half of Wui's capability elements
// (plans/wui.md §9.12a). Served at /_qore/mod/Wui/capabilities.js; every
// capability element names it in `scripts`, so it loads once, on first use.
//
// Each element is a framework-authored client hook (§9.8a) on a hidden node.
// What crosses the wire is only what hooks already have: the element's state
// arrives as attrs, actions as Element.push("call", { seq, action, args }),
// and everything going back is a hook signal the element declares and handles
// itself — `_state` (permission / reason / available), `_reply` (an action's
// result) and `_event` (a browser-initiated event such as a click-bound copy).
//
// ES5 plus Promise (the V4 language floor, docs/wui/spec.md §3.2); runs under
// tests/tui/wui-dom-check.js against fake `navigator` / `document`, which call
// it with their own `window` (isSecureContext, navigator, document, Wui).
(function (root) {
    "use strict";
    var Wui = root.Wui;
    if (!Wui || typeof Wui.hook !== "function") return;
    var nav = root.navigator || {};
    var doc = root.document || null;

    function same(a, b) { return JSON.stringify(a) === JSON.stringify(b); }
    function errorName(e) { return (e && e.name) || String(e); }
    function hidden() { return !!(doc && doc.visibilityState === "hidden"); }

    // A hook definition from a capability spec:
    //   supported()      is the API there at all (secure context checked here)
    //   permissionName   for navigator.permissions.query, when the browser knows it
    //   actions          { name: function (args...) -> value | Promise }, this = the hook
    //   mounted / updated / destroyed   the element's own extras
    function capability(spec) {
        return {
            mounted: function () {
                var self = this;
                this._st = { permission: "unknown", reason: "", available: true };
                this._sent = null;
                if (root.isSecureContext === false)
                    this._st = { permission: "unavailable", reason: "insecure", available: false };
                else if (!spec.supported())
                    this._st = { permission: "unavailable", reason: "unsupported", available: false };
                else
                    this._queryPermission();
                // §9.12a rule 13: a hidden page's capability is not current.
                this._onVisibility = function () { self._send(false); };
                if (doc && doc.addEventListener) doc.addEventListener("visibilitychange", this._onVisibility);
                if (spec.mounted) spec.mounted.call(this);
                this._send(false);
            },
            updated: function () { if (spec.updated) spec.updated.call(this); },
            destroyed: function () {
                if (doc && doc.removeEventListener) doc.removeEventListener("visibilitychange", this._onVisibility);
                if (this._perm) this._perm.onchange = null;
                if (spec.destroyed) spec.destroyed.call(this);
            },
            // §9.12a rule 12: after a reconnect, what was emitted during the
            // outage is lost — report the whole state again.
            resumed: function () { this._send(true); },
            received: function (name, data) {
                if (name !== "call" || !data) return;
                var self = this, seq = data.seq, fn = spec.actions && spec.actions[data.action];
                var reply = function (r) { r.seq = seq; self.emit("_reply", r); };
                if (typeof fn !== "function") {
                    reply({ ok: false, error: "unsupported", reason: "unsupported" });
                    return;
                }
                if (!this._usable()) {
                    reply({ ok: false, error: this._view().reason, reason: this._view().reason });
                    return;
                }
                var p;
                try { p = Promise.resolve(fn.apply(this, data.args || [])); }
                catch (e) { p = Promise.reject(e); }
                p.then(function (v) { reply({ ok: true, value: v === undefined ? null : v }); },
                       function (e) { reply(self._failure(e, false)); });
            },

            // --- shared helpers (on every capability hook) ---
            _view: function () {
                var s = this._st;
                if (s.available && hidden()) return { permission: s.permission, reason: "hidden", available: false };
                return { permission: s.permission, reason: s.reason, available: s.available };
            },
            // Only "unavailable" is refused here; a denial is the browser's to
            // repeat (an inferred one may be wrong — an unfocused page, say).
            _usable: function () { return this._st.permission !== "unavailable"; },
            _send: function (force) {
                var v = this._view();
                if (!force && this._sent && same(v, this._sent)) return;
                if (this.emit("_state", v) !== false) this._sent = v;
            },
            _set: function (patch) {
                for (var k in patch) this._st[k] = patch[k];
                this._send(false);
            },
            _queryPermission: function () {
                var self = this;
                if (!spec.permissionName || !nav.permissions || typeof nav.permissions.query !== "function") return;
                var apply = function (st) {
                    var s = String(st.state);
                    self._set({ permission: s === "granted" || s === "denied" || s === "prompt" ? s : "unknown",
                                reason: s === "denied" ? "denied" : "" });
                };
                try {
                    nav.permissions.query({ name: spec.permissionName }).then(function (st) {
                        self._perm = st;
                        apply(st);
                        st.onchange = function () { apply(st); };
                    }, function () { /* a name this browser does not know: stays "unknown" */ });
                } catch (e) {}
            },
            // A failed action, as the element reports it. NotAllowedError means
            // a missing click (§9.12a rule 8), a page without focus (Chrome
            // writes the clipboard only from the focused document), or a
            // refusal — told apart by the browser's userActivation (else
            // whether the call ran in a click) and document.hasFocus().
            _failure: function (e, inGesture) {
                var name = errorName(e);
                if (name !== "NotAllowedError") return { ok: false, error: name, reason: name };
                var active = nav.userActivation ? !!nav.userActivation.isActive : inGesture;
                if (!active) return { ok: false, error: name, reason: "needs-gesture" };
                if (doc && typeof doc.hasFocus === "function" && !doc.hasFocus())
                    return { ok: false, error: name, reason: "not-focused" };
                this._set({ permission: "denied", reason: "denied" });
                return { ok: false, error: name, reason: "denied" };
            }
        };
    }

    // --- Clipboard -------------------------------------------------------------
    // copyOnClick listens on the element's DOM PARENT and writes `data-text`
    // inside that click handler — the user activation is still fresh there.
    function bindParentClick(hook, fn) {
        var parent = hook.el.parentNode;
        if (parent === hook._clickParent) return;
        if (hook._clickParent) hook._clickParent.removeEventListener("click", hook._onClick);
        hook._clickParent = parent;
        hook._onClick = hook._onClick || function (ev) { fn.call(hook, ev); };
        if (parent) parent.addEventListener("click", hook._onClick);
    }

    function copyOnClick() {
        var self = this;
        if (this.el.getAttribute("data-copy-on-click") === null) return;
        var text = this.el.getAttribute("data-text") || "";
        var report = function (data) { self.emit("_event", { name: "copied", data: data }); };
        if (!this._usable()) {
            var why = this._view().reason;
            report({ ok: false, error: why, reason: why });
            return;
        }
        var p;
        try { p = nav.clipboard.writeText(text); } catch (e) { p = Promise.reject(e); }
        Promise.resolve(p).then(function () { report({ ok: true, chars: text.length }); },
                                function (e) { report(self._failure(e, true)); });
    }

    Wui.hook("qore.clipboard", capability({
        permissionName: "clipboard-write",
        supported: function () { return !!(nav.clipboard && typeof nav.clipboard.writeText === "function"); },
        actions: {
            writeText: function (s) {
                var n = String(s);
                return nav.clipboard.writeText(n).then(function () { return { chars: n.length }; });
            }
        },
        mounted: function () { bindParentClick(this, copyOnClick); },
        updated: function () { bindParentClick(this, copyOnClick); },
        destroyed: function () {
            if (this._clickParent) this._clickParent.removeEventListener("click", this._onClick);
            this._clickParent = null;
        }
    }));
})(typeof window !== "undefined" ? window : this);
