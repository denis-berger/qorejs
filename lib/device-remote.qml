// Rung-5 device-state seam — CLIENT relay (plans/009-tui-remote.md §6.3).
//
// A pragma-Singleton that hides the whole transport: it owns the WebSocket to
// the device, applies inbound state to the generated proxies, forwards method
// calls / property writes, and exposes only `connected` + `disconnected()` +
// `interfaceChanged()` as `Remote`. The app document never sees any of
// this — it just has `import State` (or `import Device`, the older name) and uses the proxies. "The import is the seam."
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

QtObject {
    id: root

    property bool connected: false
    signal disconnected()

    // Link status for the document to show (all read-only by convention; the
    // relay writes them):
    //   state      "connecting"   first dial, never up yet (offline start)
    //              "connected"
    //              "reconnecting" down, a redial is in flight or scheduled
    //              "offline"      down, nothing will redial (autoReconnect off)
    //              "stale"        the device's interface changed — final
    //   transport  "ws" | "wss" | "ble" | "local" (the same process)     endpoint  host:port, or the BLE name
    //   link       transport detail while up — BLE {name, mtu}; else {}
    //   lastError  why the link last went down ("" while up)
    //   since      Date.now() of the last state change
    //   attempts   redials since the link was last up
    // link.phy follows the BLE link's PHY ("1M" | "2M" | "Coded"; tx/rx when
    // they differ) — at link-up and on every change the device reports.
    property string state: "connected"
    property string transport: ""
    property string endpoint: ""
    property var link: ({})
    property string lastError: ""
    property real since: Date.now()
    property int attempts: 0
    // Redial by itself while down (off: the document decides, through
    // reconnect()). The first redial comes reconnectDelay ms after the drop,
    // each next one waits twice as long, capped at reconnectInterval — a
    // device that blipped is back at once, one that is gone costs a dial
    // every reconnectInterval. reconnectDelay >= reconnectInterval = a fixed
    // period.
    property bool autoReconnect: false
    property int reconnectDelay: 250
    property int reconnectInterval: 3000
    // The device's interface no longer matches the proxies generated from it.
    // Types are already compiled and cannot be regenerated in place — a document
    // can surface this and the operator restarts the client.
    signal interfaceChanged()

    // objectId -> its proxy instances (a document may use a type more than
    // once); request_id -> {resolve,reject}. The keys come
    // off the wire: without a null prototype, an id of "__proto__" would write
    // the device's values into Object.prototype.
    property var _proxies: Object.create(null)
    property var _state: Object.create(null)   // objectId -> {prop: lastValue}, replayed on register
    property var _pending: Object.create(null)
    property int _rid: 0

    property string _url: ""
    property string _hash: ""       // InterfaceDesc hash the proxies were built from
    property bool _stale: false     // guard tripped: ignore everything from here on
    property var _ws: null
    property var _opts: ({})        // open() options, reused by reconnect()
    property bool _everUp: false
    property var _phyAsk: null      // {resolve, reject} of requestPhy() in flight

    // Is the device still there? One that lost power or left the network closes
    // nothing, and TCP notices after minutes: the document would go on showing old
    // values as current. So a quiet link is asked ({t:"ping"}), and one that does
    // not answer ({t:"pong"}) in time is given up. Not on a BLE link, which knows by
    // itself, nor within one process; and a device that never answered one does not know the question.
    // idleInterval 0 = never ask.
    readonly property bool _knowsItself: transport === "ble" || transport === "local"
    property int idleInterval: 10000
    property int answerTimeout: 5000
    property bool _answers: false   // answered on this connection
    property bool _heard: false     // a frame came since the last question
    property real _asked: 0
    property string _why: ""        // why the relay itself gave the link up
    property Timer _idle: Timer {
        interval: Math.max(1, root.idleInterval)
        repeat: true
        running: root.connected && root.idleInterval > 0 && !root._knowsItself
                 && !root._answer.running
        onTriggered: root._ask()
    }
    property Timer _answer: Timer {
        interval: root.answerTimeout
        onTriggered: {
            if (root._heard || !root._answers || !root.connected) return;
            // Much too late: this machine was suspended, and the answer may be waiting.
            if (Date.now() - root._asked > 3 * interval) { root._ask(); return; }
            root._why = "no answer from the device";
            if (typeof root._ws.abort === "function") root._ws.abort();
            else root._ws.close(1000, root._why);
            // A browser's socket reports it seconds later.
            if (root.connected) root._closed(1006, "");
        }
    }
    function _ask() {
        if (idleInterval <= 0 || _knowsItself || !connected) return;
        _heard = false;
        _asked = Date.now();
        _ws.send(JSON.stringify({ t: "ping" }));
        _answer.restart();
    }

    // A new interval restarts a running Timer, so each attempt re-arms it
    // with the next, longer delay.
    property Timer _redial: Timer {
        interval: Math.max(1, Math.min(root.reconnectInterval,
                                       root.reconnectDelay * Math.pow(2, root.attempts)))
        repeat: true
        running: root.autoReconnect && !root.connected && root.state !== "stale" && root._ws !== null
        onTriggered: root.reconnect()
    }

    function _setState(s) {
        if (state === s) return;
        state = s;
        since = Date.now();
    }
    function _down(why) {
        lastError = why;
        link = ({});
        _setState(autoReconnect ? (_everUp ? "reconnecting" : "connecting") : "offline");
    }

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
        var m = /^(wss?|ble|local):(?:\/\/)?([^\/]*)/.exec(_url);
        transport = m ? m[1] : "";
        endpoint = m ? m[2] : _url;
        ws.connected.connect(function () {
            if (root._stale) return;
            root._everUp = true;
            root._answers = false;
            root.attempts = 0;
            root.lastError = "";
            root.link = typeof ws.linkInfo === "function" ? ws.linkInfo() : ({});
            if (root.transport === "ble" && root.link.name) root.endpoint = root.link.name;
            root.connected = true;
            root._setState("connected");
        });
        ws.closed.connect(function (code, reason) { root._closed(code, reason); });
        ws.error.connect(function (e) {
            console.warn("Device.Remote error:", e);
            if (!root.connected && !root._stale) root.lastError = String(e);
        });
        ws.message.connect(function (text) { root._deliver(text); });
        root.connected = (live === undefined) || !!live;
        _everUp = root.connected;
        if (root.connected && typeof ws.linkInfo === "function") {
            link = ws.linkInfo();
            if (transport === "ble" && link.name) endpoint = link.name;
        }
        _setState(root.connected ? "connected" : "connecting");
        _ask();
    }

    // `qorejs --serve-web --shared-state`: the state document runs in this process, and
    // the host has put one end of a link to it into this engine. The state is here when
    // the first proxy registers, in time for the first paint.
    Component.onCompleted: {
        if (typeof __qoreStateLink === "undefined") return;
        adopt(__qoreStateLink, "local:", "");
        __qoreStateLink.open().forEach(function (text) { root._deliver(text); });
    }

    function _closed(code, reason) {
        _failPending("device disconnected");
        if (_phyAsk) { _phyAsk.reject(new Error("link down")); _phyAsk = null; }
        var was = connected, why = _why || (reason ? String(reason) : "closed (code " + code + ")");
        _why = "";
        _answer.stop();
        connected = false;
        if (!_stale) _down(why);
        if (was) disconnected();
    }

    // Asks the BLE link for a PHY: "1m" | "2m" | "coded" | "coded/s2" |
    // "coded/s8" | a set "2m,1m". The device carries it out (Web Bluetooth has
    // no PHY control) within its --ble-phy-allow set. -> Promise {tx, rx};
    // rejects off BLE, while down, or when the device refuses.
    function requestPhy(want) {
        if (transport !== "ble") return Promise.reject(new Error("not a BLE link"));
        if (!connected) return Promise.reject(new Error("link down"));
        if (_phyAsk) _phyAsk.reject(new Error("superseded"));
        var ask = {};
        var p = new Promise(function (resolve, reject) { ask.resolve = resolve; ask.reject = reject; });
        _phyAsk = ask;
        _phyTimer.restart();
        _ws.send(JSON.stringify({ t: "blephy", want: String(want) }));
        return p;
    }
    property Timer _phyTimer: Timer {
        interval: 20000        // > the device's own 12 s (collision retries)
        onTriggered: {
            var ask = root._phyAsk;
            root._phyAsk = null;
            if (ask) ask.reject(new Error("no answer from the device"));
        }
    }
    function _onPhy(f) {
        var ask = _phyAsk;
        _phyAsk = null;
        _phyTimer.stop();
        if (f.error) {
            if (ask) ask.reject(new Error(f.error));
            else console.warn("Device.Remote: PHY:", f.error);
            return;
        }
        var phy = f.tx === f.rx ? f.tx : f.tx + "/" + f.rx;
        link = Object.assign({}, link, { phy: phy });
        if (ask) ask.resolve({ tx: f.tx, rx: f.rx });
    }

    // Re-opens the same endpoint after a disconnect — by the document, or by
    // the relay itself with autoReconnect. A BLE page keeps one dial at a
    // time itself (a gatt.connect() takes seconds); a ws dial still pending
    // is replaced by the new one.
    function reconnect() {
        if (_stale || !_ws || !_url || connected) return;
        attempts++;
        _setState(_everUp ? "reconnecting" : "connecting");
        _ws.open(_url, _opts);
    }

    // Proxies self-register in their Component.onCompleted — which happens when
    // the app document loads, i.e. AFTER the connect-time dump has arrived. Every
    // applied value is therefore cached and replayed on registration; without it
    // a property that never changes again (a device's `readonly model`) would
    // stay at its zero value forever.
    function register(id, obj) {
        if (!_proxies[id]) _proxies[id] = [];
        _proxies[id].push(obj);
        var cached = _state[id];
        for (var k in cached) _assign(obj, k, cached[k]);
    }
    // ...and leave in their Component.onDestruction.
    function unregister(id, obj) {
        if (_proxies[id])
            _proxies[id] = _proxies[id].filter(function (p) { return p !== obj; });
    }

    // Method call -> Promise, resolved by the correlated {t:"ret"} frame.
    // Mirrors signalToPromise (promise.cpp): resolve fires from the ws.message
    // signal handler, so microtasks drain (quirks #4/#33 satisfied).
    function call(id, method, args) {
        var rid = ++_rid;
        var p = new Promise(function (resolve, reject) {
            root._pending[rid] = { resolve: resolve, reject: reject };
        });
        // Down, a call would go nowhere and never settle: _failPending has
        // already run for this drop. Reject THIS call only.
        if (_stale || !_ws || !connected) {
            _failOne(rid, _stale ? "device interface changed" : "not connected");
            return p;
        }
        _ws.send(JSON.stringify({ t: "call", rid: rid, id: id, method: method, args: args || [] }));
        return p;
    }

    // Client-originated property write. The proxy takes the value at once: the
    // device does not echo an accepted write back to its writer, only the value
    // it ended up with if that is a different one (clamped, rounded, refused).
    // Not while down: the write goes nowhere, and values are frozen (§10.8).
    function setProp(id, name, value) {
        if (_stale || !_ws || !connected) return;
        _ws.send(JSON.stringify({ t: "set", id: id, name: name, value: value }));
        _apply(id, name, value);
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
        if (!_state[id]) _state[id] = Object.create(null);
        _state[id][name] = value;
        _each(id, function (pr) { root._assign(pr, name, value); });
    }

    // The generated proxy declares every streamed property; warn (don't
    // crash) about one it doesn't have, or a value of the wrong type.
    function _assign(pr, name, value) {
        try { pr[name] = value; }               // external write drives bindings
        catch (e) { console.warn("Device: cannot set", name + ":", e.message); }
    }

    // A handler may create or destroy proxies: walk a copy, skip the gone ones.
    function _each(id, fn) {
        (_proxies[id] || []).slice().forEach(function (pr) {
            if (root._proxies[id].indexOf(pr) >= 0) fn(pr);
        });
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
        root.lastError = "device interface changed";
        root.link = ({});
        root._setState("stale");
        root.interfaceChanged();
        if (_ws) _ws.close(4003, "interface changed");
        return false;
    }

    function _deliver(text) {
        if (_stale) return;
        _heard = true;
        if (_idle.running) _idle.restart();         // asked only after silence
        var f;
        try { f = JSON.parse(text); } catch (e) { return; }
        if (f.t === "iface") {
            if (_checkIface(f)) _ask();             // identified, on a device that wants that
        } else if (f.t === "dump") {
            var props = f.props || {};
            for (var k in props) _apply(f.id, k, props[k]);
        } else if (f.t === "prop") {
            _apply(f.id, f.name, f.value);
        } else if (f.t === "sig") {
            _each(f.id, function (pr) {
                if (typeof pr[f.name] === "function")
                    pr[f.name].apply(pr, f.args || []);   // fire proxy signal -> onXyz
            });
        } else if (f.t === "ret") {
            var d = _pending[f.rid];
            if (!d) return;
            delete _pending[f.rid];
            if (f.error) d.reject(new Error(f.error)); else d.resolve(f.value);
        } else if (f.t === "pong") {
            _answers = true;
        } else if (f.t === "blephy") {
            _onPhy(f);
        } else if (f.t === "error") {
            console.warn("Device.Remote:", f.msg);
        }
    }
}
