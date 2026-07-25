// Rung-5 device-state seam — CLIENT relay (tui-remote.md §6.3, POC).
//
// A pragma-Singleton that hides the whole transport: it owns the WebSocket to
// the device, applies inbound state to the hand-written proxies, forwards
// method calls / property writes, and exposes only `connected` + `disconnected()`
// as `Device.Remote`. The app document (app.qml) never sees any of this — it
// just `import Device` and uses the proxies. "The import is the seam."
//
// argv[1] = "host:port" of the serving device (qorejs script arg).
pragma Singleton
import QtQml
import Qore.HttpServer

QtObject {
    id: root

    property bool connected: false
    signal disconnected()

    // objectId -> proxy instance; request_id -> {resolve,reject}
    property var _proxies: ({})
    property var _pending: ({})
    property int _rid: 0

    property var _ws: WebSocket {
        onConnected: root.connected = true
        onClosed: { root._failPending("device disconnected"); root.connected = false; root.disconnected() }
        onError: function(e) { console.warn("Device.Remote error:", e) }
        onMessage: function(text) { root._deliver(text) }
    }

    // Proxies self-register in their Component.onCompleted.
    function register(id, obj) { _proxies[id] = obj }

    // Method call -> Promise, resolved by the correlated {t:"ret"} frame.
    // Mirrors signalToPromise (promise.cpp): resolve fires from the ws.message
    // signal handler, so microtasks drain (quirks #4/#33 satisfied).
    function call(id, method, args) {
        var rid = ++_rid;
        var p = new Promise(function (resolve, reject) {
            root._pending[rid] = { resolve: resolve, reject: reject };
        });
        _ws.send(JSON.stringify({ t: "call", rid: rid, id: id, method: method, args: args || [] }));
        return p;
    }

    // Client-originated property write. The device suppresses the echo.
    function setProp(id, name, value) {
        _ws.send(JSON.stringify({ t: "set", id: id, name: name, value: value }));
    }

    // On disconnect (or a forced flush), reject every still-open call() promise
    // so its .then/.catch settles — otherwise an in-flight call hangs forever
    // (V4 swallows the unhandled rejection, quirk #17). Resolving/rejecting here
    // is safe: it fires from the ws.closed signal handler, so microtasks drain.
    function _failPending(reason) {
        for (var rid in _pending) {
            var d = _pending[rid];
            delete _pending[rid];
            d.reject(new Error(reason));
        }
    }

    function _apply(id, name, value) {
        var pr = _proxies[id];
        if (!pr) return;
        // The proxy must declare every streamed property; warn (don't crash) if
        // the device exposes one the hand-written proxy is missing.
        try { pr[name] = value; }               // external write drives bindings
        catch (e) { console.warn("Device: proxy", id, "has no property", name); }
    }

    function _deliver(text) {
        var f;
        try { f = JSON.parse(text); } catch (e) { return; }
        if (f.t === "dump") {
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

    Component.onCompleted: {
        var hp = String(argv[1] || "127.0.0.1:4242");
        var c = hp.lastIndexOf(":");
        var host = (c >= 0) ? hp.slice(0, c) : hp;
        var port = (c >= 0) ? hp.slice(c + 1) : "4242";
        _ws.open("ws://" + host + ":" + port + "/device");
    }
}
