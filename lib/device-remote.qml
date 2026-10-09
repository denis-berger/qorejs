// Rung-5 device-state seam — CLIENT relay (plans/tui-remote.md §6.3).
//
// A pragma-Singleton that hides the whole transport: it owns the WebSocket to
// the device, applies inbound state to the generated proxies, forwards method
// calls / property writes, and exposes only `connected` + `disconnected()` +
// `interfaceChanged()` as `Device.Remote`. The app document never sees any of
// this — it just `import Device` and uses the proxies. "The import is the seam."
//
// Hand-written on purpose: this is transport, not interface. The generator
// (lib/device-proxy.js) copies this file verbatim into the module it builds, so
// every host — the example client host, a future `--remote-state` — shares it.
//
// The socket is NOT opened here. The host already connected it to fetch the
// InterfaceDesc the proxies were generated from; it hands that live socket over
// with adopt() — one client, one connection, whatever else the device is
// serving at the time.
pragma Singleton
import QtQml
import Qore.HttpServer

QtObject {
    id: root

    property bool connected: false
    signal disconnected()
    // The device's interface no longer matches the proxies generated from it.
    // Types are already compiled and cannot be regenerated in place — a document
    // can surface this and the operator restarts the client.
    signal interfaceChanged()

    // objectId -> proxy instance; request_id -> {resolve,reject}
    property var _proxies: ({})
    property var _state: ({})       // objectId -> {prop: lastValue}, replayed on register
    property var _pending: ({})
    property int _rid: 0

    property string _url: ""
    property string _hash: ""       // InterfaceDesc hash the proxies were built from
    property bool _stale: false     // guard tripped: ignore everything from here on
    property var _ws: null
    property var _opts: ({})        // open() options, reused by reconnect()

    // Takes over the host's socket. `hash` is the device's InterfaceDesc hash
    // at codegen time (§10.14 version guard). `live` false = the socket is not
    // open yet (offline start from a cached interface, wui-local-home §4):
    // `connected` stays false until it comes up. `opts` are the open() options
    // (TLS trust, credentials) — reconnect() must dial with the same ones.
    function adopt(ws, url, hash, live, opts) {
        _ws = ws;
        _url = url || "";
        _hash = hash || "";
        _opts = opts || ({});
        ws.connected.connect(function () { root.connected = true; });
        ws.closed.connect(function () {
            root._failPending("device disconnected");
            root.connected = false;
            root.disconnected();
        });
        ws.error.connect(function (e) { console.warn("Device.Remote error:", e); });
        ws.message.connect(function (text) { root._deliver(text); });
        root.connected = (live === undefined) || !!live;
    }

    // Re-opens the same endpoint after a disconnect. No automatic retry: a
    // document decides when (and whether) to reconnect.
    function reconnect() {
        if (_stale || !_ws || !_url) return;
        _ws.open(_url, _opts);
    }

    // Proxies self-register in their Component.onCompleted — which happens when
    // the app document loads, i.e. AFTER the connect-time dump has arrived. Every
    // applied value is therefore cached and replayed on registration; without it
    // a property that never changes again (a device's `readonly model`) would
    // stay at its zero value forever.
    function register(id, obj) {
        _proxies[id] = obj;
        var cached = _state[id];
        if (!cached) return;
        for (var k in cached) _apply(id, k, cached[k]);
    }

    // Method call -> Promise, resolved by the correlated {t:"ret"} frame.
    // Mirrors signalToPromise (promise.cpp): resolve fires from the ws.message
    // signal handler, so microtasks drain (quirks #4/#33 satisfied).
    function call(id, method, args) {
        var rid = ++_rid;
        var p = new Promise(function (resolve, reject) {
            root._pending[rid] = { resolve: resolve, reject: reject };
        });
        // Reject THIS call only — a dead link is not a reason to tear down calls
        // that are still legitimately in flight (the guard path already flushed
        // them, and `!_ws` alone reaches here without any flush having happened).
        if (_stale || !_ws) {
            _failOne(rid, _stale ? "device interface changed" : "not connected");
            return p;
        }
        _ws.send(JSON.stringify({ t: "call", rid: rid, id: id, method: method, args: args || [] }));
        return p;
    }

    // Client-originated property write. The device suppresses the echo.
    function setProp(id, name, value) {
        if (_stale || !_ws) return;
        _ws.send(JSON.stringify({ t: "set", id: id, name: name, value: value }));
    }

    // On disconnect (or a forced flush), reject every still-open call() promise
    // so its .then/.catch settles — otherwise an in-flight call hangs forever
    // (V4 swallows the unhandled rejection, quirk #17). Resolving/rejecting here
    // is safe: it fires from the ws.closed signal handler, so microtasks drain.
    function _failPending(reason) {
        for (var rid in _pending) _failOne(rid, reason);
    }

    function _failOne(rid, reason) {
        var d = _pending[rid];
        if (!d) return;
        delete _pending[rid];
        d.reject(new Error(reason));
    }

    function _apply(id, name, value) {
        if (!_state[id]) _state[id] = {};
        _state[id][name] = value;
        var pr = _proxies[id];
        if (!pr) return;
        // The generated proxy declares every streamed property; warn (don't
        // crash) if the device sends one it doesn't have.
        try { pr[name] = value; }               // external write drives bindings
        catch (e) { console.warn("Device: proxy", id, "has no property", name); }
    }

    // §10.14: a reconnect that lands on a changed device must fail cleanly, not
    // half-bind. Values freeze at their last state (§10.8) and stay there.
    function _checkIface(f) {
        if (!_hash || !f.hash || f.hash === _hash) return true;
        console.error("Device: interface changed (built for " + _hash +
                      ", device now " + f.hash + ") — restart the client");
        _stale = true;
        _failPending("device interface changed");
        root.connected = false;
        root.interfaceChanged();
        if (_ws) _ws.close(4003, "interface changed");
        return false;
    }

    function _deliver(text) {
        if (_stale) return;
        var f;
        try { f = JSON.parse(text); } catch (e) { return; }
        if (f.t === "iface") {
            _checkIface(f);
        } else if (f.t === "dump") {
            var props = f.props || {};
            for (var k in props) _apply(f.id, k, props[k]);
        } else if (f.t === "prop") {
            _apply(f.id, f.name, f.value);
        } else if (f.t === "sig") {
            var pr = _proxies[f.id];
            if (pr && typeof pr[f.name] === "function")
                pr[f.name].apply(pr, f.args || []);   // fire proxy signal -> onXyz
        } else if (f.t === "ret") {
            var d = _pending[f.rid];
            if (!d) return;
            delete _pending[f.rid];
            if (f.error) d.reject(new Error(f.error)); else d.resolve(f.value);
        } else if (f.t === "error") {
            console.warn("Device.Remote:", f.msg);
        }
    }
}
