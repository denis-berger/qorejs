// capabilities.js — the browser half of Wui's capability elements
// (plans/020-wui.md §9.12a). Served at /_qore/mod/Wui/capabilities.js; every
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
    //   hiddenOk         stays available on a hidden page (a notification or an
    //                    alarm sound is FOR a page nobody looks at); else rule 13
    //   permission(s)    the browser's answer, now and whenever it changes
    //   sticky           its gesture rule is sticky activation (audio: some
    //                    earlier click), not transient (a fresh click)
    //   mounted / updated / destroyed / resumed   the element's own extras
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
            resumed: function () {
                this._send(true);
                if (spec.resumed) spec.resumed.call(this);
            },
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
                if (s.available && !spec.hiddenOk && hidden()) return { permission: s.permission, reason: "hidden", available: false };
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
                    var patch = { permission: s === "granted" || s === "denied" || s === "prompt" ? s : "unknown",
                                  reason: s === "denied" ? "denied" : "" };
                    // A refusal taken back (in the browser's site settings).
                    if (s !== "denied" && self._st.reason === "denied") patch.available = true;
                    self._set(patch);
                    if (spec.permission) spec.permission.call(self, s);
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
                var ua = nav.userActivation;
                var active = ua ? !!(spec.sticky ? ua.hasBeenActive : ua.isActive) : inGesture;
                if (!active) return { ok: false, error: name, reason: "needs-gesture" };
                if (doc && typeof doc.hasFocus === "function" && !doc.hasFocus())
                    return { ok: false, error: name, reason: "not-focused" };
                this._set({ permission: "denied", reason: "denied" });
                return { ok: false, error: name, reason: "denied" };
            }
        };
    }

    // --- Clipboard -------------------------------------------------------------
    // copyOnClick listens on the element's DOM PARENT and writes the hidden
    // node's text (Clipboard.text) inside that click handler — the user
    // activation is still fresh there.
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
        var text = this.el.textContent || "";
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

    function attr(el, name, def) { var v = el.getAttribute(name); return v === null ? def : v; }

    // --- Notification ----------------------------------------------------------
    // new Notification() where the browser has it (desktop); Chrome on Android
    // throws "Illegal constructor" and wants ServiceWorkerRegistration
    // .showNotification() — notification-sw.js, registered on first need. Its
    // click comes back as a message carrying the hook's key.
    var SW_URL = "/_qore/mod/Wui/notification-sw.js";
    var swReady = null, swListens = false, byKey = {}, nextKey = 1;
    var pageKey = Math.random().toString(36).slice(2);   // tells this page's notifications apart

    function serviceWorker() {
        if (swReady) return swReady;
        var sw = nav.serviceWorker;
        if (!sw || typeof sw.register !== "function")
            return Promise.reject({ name: "unsupported" });
        if (!swListens) sw.addEventListener("message", function (ev) {
            var d = ev.data || {};
            if (d.qoreNotification !== "click" || d.page !== pageKey) return;
            // Tells the worker which tab to bring forward.
            if (ev.ports && ev.ports[0]) ev.ports[0].postMessage("mine");
            var hook = byKey[d.key];
            if (hook) hook.emit("_event", { name: "activated", data: { tag: d.tag || "" } });
        });
        swListens = true;
        if (typeof sw.startMessages === "function") sw.startMessages();
        // Not sw.ready: that waits for a worker whose scope covers the PAGE,
        // and this one's scope is /_qore/mod/Wui/ — it would never resolve.
        swReady = sw.register(SW_URL).then(activeRegistration);
        swReady.then(null, function () { swReady = null; });   // try again next time
        return swReady;
    }

    function activeRegistration(reg) {
        if (reg.active) return reg;
        var w = reg.installing || reg.waiting;
        if (!w) throw { name: "unsupported" };
        return new Promise(function (resolve, reject) {
            w.addEventListener("statechange", function () {
                if (w.state === "activated") resolve(reg);
                else if (w.state === "redundant") reject({ name: "unsupported" });
            });
        });
    }

    function notificationPermission(hook) {
        var N = root.Notification;
        var ua = nav.userActivation;
        // Asking without a click is refused (Firefox, Safari) or counted as
        // ignored (Chrome blocks the site after a few): leave the question to
        // a click — requestOnClick, or show() called from a handler in time.
        if (N.permission === "default" && ua && !ua.isActive)
            return Promise.reject({ name: "needs-gesture" });
        var p = N.permission === "granted" ? Promise.resolve("granted")
              : N.permission === "denied" ? Promise.resolve("denied")
              : new Promise(function (resolve) {
                    // Older Safari: callback form, no Promise.
                    var r = N.requestPermission(resolve);
                    if (r && typeof r.then === "function") r.then(resolve, function () { resolve("default"); });
                });
        return p.then(function (st) {
            if (st === "granted") { hook._set({ permission: "granted", reason: "" }); return; }
            if (st === "denied") {
                hook._set({ permission: "denied", reason: "denied" });
                throw { name: "denied" };
            }
            // Still "default": closed unanswered, or refused for want of a click.
            throw { name: ua && !ua.isActive ? "needs-gesture" : "dismissed" };
        });
    }

    function showNotification(hook, o) {
        o = o || {};
        var el = hook.el;
        var title = String(o.title !== undefined ? o.title : attr(el, "title", ""));
        var opts = { body: String(o.body !== undefined ? o.body : attr(el, "data-body", "")) };
        var tag = String(o.tag !== undefined ? o.tag : attr(el, "data-tag", ""));
        var icon = o.icon !== undefined ? o.icon : attr(el, "data-icon", "");
        if (tag) opts.tag = tag;
        if (icon) opts.icon = String(icon);
        if (attr(el, "data-require-interaction", null) !== null) opts.requireInteraction = true;
        return notificationPermission(hook).then(function () {
            try {
                var n = new root.Notification(title, opts);
                n.onclick = function () {
                    if (typeof root.focus === "function") root.focus();
                    n.close();
                    hook.emit("_event", { name: "activated", data: { tag: tag } });
                };
                return { tag: tag };
            } catch (e) {
                if (errorName(e) !== "TypeError") throw e;
            }
            opts.data = { page: pageKey, key: hook._key, tag: tag };
            return serviceWorker().then(function (reg) {
                return reg.showNotification(title, opts);
            }).then(function () { return { tag: tag }; });
        });
    }

    function requestOnClick() {
        if (this.el.getAttribute("data-request-on-click") === null) return;
        if (!this._usable() || root.Notification.permission !== "default") return;
        notificationPermission(this).then(null, function () {});
    }

    Wui.hook("qore.notification", capability({
        permissionName: "notifications",
        hiddenOk: true,
        supported: function () { return typeof root.Notification === "function"; },
        actions: { show: function (o) { return showNotification(this, o); } },
        mounted: function () {
            this._key = nextKey++;
            byKey[this._key] = this;
            var st = root.Notification && root.Notification.permission;
            if (this._st.permission === "unknown" && (st === "granted" || st === "denied"))
                this._st = { permission: st, reason: st === "denied" ? "denied" : "", available: true };
            else if (this._st.permission === "unknown" && st === "default")
                this._st.permission = "prompt";
            bindParentClick(this, requestOnClick);
        },
        updated: function () { bindParentClick(this, requestOnClick); },
        destroyed: function () {
            delete byKey[this._key];
            if (this._clickParent) this._clickParent.removeEventListener("click", this._onClick);
            this._clickParent = null;
        }
    }));

    // --- SoundEffect -----------------------------------------------------------
    // An <audio> per element. Autoplay rules want some earlier click (sticky
    // activation); iOS also wants each media element started once inside a
    // click — so the first click anywhere plays it muted and stops it
    // (§9.12a rule 8), unless a real play() came in meanwhile.
    function applyAudio(hook) {
        var a = hook._audio, el = hook.el;
        var src = attr(el, "data-source", "");
        if (src && a.getAttribute("src") !== src) a.setAttribute("src", src);
        var vol = parseFloat(attr(el, "data-volume", "1"));
        a.volume = isNaN(vol) ? 1 : Math.max(0, Math.min(1, vol));
        if (!hook._unlocking) a.muted = attr(el, "data-muted", null) !== null;
        var loops = parseInt(attr(el, "data-loops", "1"), 10);
        a.loop = loops === -2;                  // SoundEffect.Infinite
        return isNaN(loops) ? 1 : loops;
    }

    function setPlaying(hook, on) {
        if (hook._playing === on) return;
        hook._playing = on;
        hook.emit("_event", { name: "playing", data: on });
    }

    Wui.hook("qore.sound", capability({
        hiddenOk: true,
        sticky: true,
        supported: function () { return typeof root.Audio === "function"; },
        actions: {
            play: function () {
                var self = this, a = this._audio;
                this._plays++;                  // an unlock in flight must not pause this
                this._unlocking = false;
                var loops = applyAudio(this);
                this._left = loops > 1 ? loops - 1 : 0;
                try { a.currentTime = 0; } catch (e) {}
                return Promise.resolve(a.play()).then(function () {
                    self._set({ permission: "granted", reason: "" });
                    return null;
                });
            },
            stop: function () {
                this._left = 0;
                this._audio.pause();
                try { this._audio.currentTime = 0; } catch (e) {}
                setPlaying(this, false);
                return null;
            }
        },
        mounted: function () {
            var self = this, a = this._audio = new root.Audio();
            a.preload = "auto";
            this._plays = 0;
            this._left = 0;
            this._playing = false;
            applyAudio(this);
            a.addEventListener("playing", function () { if (!self._unlocking) setPlaying(self, true); });
            a.addEventListener("pause", function () { if (!self._unlocking && !a.ended) setPlaying(self, false); });
            // Another source: the browser stops the old one without a "pause".
            a.addEventListener("emptied", function () {
                self._left = 0;
                if (!self._unlocking) setPlaying(self, false);
            });
            a.addEventListener("ended", function () {
                if (self._left > 0) {
                    self._left--;
                    try { a.currentTime = 0; } catch (e) {}
                    Promise.resolve(a.play()).then(null, function () { setPlaying(self, false); });
                } else {
                    setPlaying(self, false);
                }
            });
            if (this._st.permission === "unknown" && this._st.available) {
                var ua = nav.userActivation;
                this._st.permission = ua && ua.hasBeenActive ? "granted" : "prompt";
            }
            this._unlock = function () {
                self._removeUnlock();
                if (!a.paused) return;          // a real play() is already sounding
                var plays = self._plays;
                self._unlocking = true;
                a.muted = true;
                Promise.resolve(a.play()).then(function () {
                    if (self._plays === plays) { a.pause(); try { a.currentTime = 0; } catch (e) {} }
                    self._unlocking = false;
                    applyAudio(self);
                    self._set({ permission: "granted", reason: "" });
                }, function () { self._unlocking = false; applyAudio(self); });
            };
            this._removeUnlock = function () {
                if (!doc || !doc.removeEventListener) return;
                ["click", "keydown", "touchend"].forEach(function (t) { doc.removeEventListener(t, self._unlock, true); });
            };
            if (doc && doc.addEventListener)
                ["click", "keydown", "touchend"].forEach(function (t) { doc.addEventListener(t, self._unlock, true); });
        },
        updated: function () { if (this._audio) applyAudio(this); },
        resumed: function () { this.emit("_event", { name: "playing", data: this._playing }); },
        destroyed: function () {
            this._removeUnlock();
            this._left = 0;
            this._audio.pause();
            this._audio.removeAttribute("src");
        }
    }));

    // --- PositionSource --------------------------------------------------------
    // watchPosition while data-active; fixes go up as `_event position`, at
    // most one per data-interval ms (the latest wins). The browser's own
    // GeolocationPosition -> plain data under Qt's names.
    function plainPosition(p) {
        var c = p.coords || {};
        return { latitude: c.latitude, longitude: c.longitude, altitude: c.altitude,
                 horizontalAccuracy: c.accuracy, verticalAccuracy: c.altitudeAccuracy,
                 speed: c.speed, direction: c.heading, timestamp: p.timestamp };
    }
    function positionReason(e) {
        var code = e && e.code;
        return code === 1 ? "denied" : code === 2 ? "position-unavailable" : code === 3 ? "timeout" : errorName(e);
    }
    function positionError(hook, e) {
        var why = positionReason(e);
        if (why === "denied") {
            // A watch that was refused never reports again, not even once allowed.
            if (hook._watch !== null) nav.geolocation.clearWatch(hook._watch);
            hook._watch = null;
            hook._denied = true;
            hook._set({ permission: "denied", reason: why, available: false });
        } else if (why === "position-unavailable") hook._set({ reason: why, available: false });
        else hook._set({ reason: why });
    }
    function positionFix(hook, p) {
        var allowed = hook._denied;
        hook._denied = false;
        hook._last = plainPosition(p);
        hook._set({ permission: "granted", reason: "", available: true });
        if (allowed) syncWatch(hook);
    }
    function sendPosition(hook) {
        if (hook._timer) return;                // a send is due: it takes the latest
        var gap = parseInt(attr(hook.el, "data-interval", "0"), 10) || 0;
        var wait = hook._sentAt + gap - Date.now();
        var send = function () {
            hook._timer = null;
            hook._sentAt = Date.now();
            hook.emit("_event", { name: "position", data: hook._last });
        };
        if (wait <= 0) send();
        else hook._timer = setTimeout(send, wait);
    }
    function syncWatch(hook) {
        var el = hook.el, geo = nav.geolocation;
        var active = attr(el, "data-active", null) !== null;
        if (!active) hook._denied = false;      // switched on again, it asks again
        var want = active && hook._usable() && !hook._denied;
        var high = attr(el, "data-high-accuracy", null) !== null;
        if (hook._watch !== null && (!want || high !== hook._watchHigh)) {
            geo.clearWatch(hook._watch);
            hook._watch = null;
        }
        if (!want || hook._watch !== null) return;
        hook._watchHigh = high;
        hook._watch = geo.watchPosition(function (p) { positionFix(hook, p); sendPosition(hook); },
                                        function (e) { positionError(hook, e); },
                                        { enableHighAccuracy: high, maximumAge: 0 });
    }

    Wui.hook("qore.position", capability({
        permissionName: "geolocation",
        permission: function (s) {
            if (s === "denied" || !this._denied) return;
            this._denied = false;
            syncWatch(this);
        },
        supported: function () { return !!(nav.geolocation && typeof nav.geolocation.watchPosition === "function"); },
        actions: {
            update: function (timeout) {
                var self = this, high = attr(this.el, "data-high-accuracy", null) !== null;
                return new Promise(function (resolve, reject) {
                    nav.geolocation.getCurrentPosition(
                        function (p) { positionFix(self, p); resolve(self._last); },
                        function (e) { positionError(self, e); reject({ name: positionReason(e) }); },
                        { enableHighAccuracy: high, maximumAge: 0, timeout: timeout > 0 ? timeout : Infinity });
                });
            }
        },
        mounted: function () {
            this._watch = null;
            this._denied = false;
            this._last = null;
            this._sentAt = 0;
            this._timer = null;
            syncWatch(this);
        },
        updated: function () { syncWatch(this); },
        resumed: function () { if (this._last) this.emit("_event", { name: "position", data: this._last }); },
        destroyed: function () {
            if (this._watch !== null) nav.geolocation.clearWatch(this._watch);
            this._watch = null;
            if (this._timer) clearTimeout(this._timer);
            this._timer = null;
        }
    }));
})(typeof window !== "undefined" ? window : this);
