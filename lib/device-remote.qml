// `Remote` of the `State` module: the link to the device. It writes the state that comes in to
// the generated proxies and sends their calls and writes; the document only imports `State`
// (docs/tui/15-device-state.md). lib/device-proxy.js copies this file into the module as it is.
//
// The host opens the socket, since it needs the interface to make the proxies, and hands it
// over with adopt().
pragma Singleton
import QtQml

QtObject {
    id: root

    property bool connected: false
    signal disconnected()

    // The state of the link, for the document to show; only the relay writes it.
    //   state      "connecting"   the first time, not up yet (started offline)
    //              "connected"
    //              "reconnecting" down, tries again or will
    //              "offline"      down, nothing tries again (autoReconnect is off)
    //              "stale"        the device has another interface now: final
    //   transport  "ws" | "wss" | "ble" | "local" (the same process)
    //   endpoint   host:port, or the name of the BLE device
    //   link       BLE: {name, mtu, phy}, phy "1M" | "2M" | "Coded", or tx/rx if they differ
    //   lastError  why it went down, "" while up
    //   since      Date.now() of the last change of `state`
    //   attempts   to connect since it was last up
    property string state: "connected"
    property string transport: ""
    property string endpoint: ""
    property var link: ({})
    property string lastError: ""
    property real since: Date.now()
    property int attempts: 0
    // Connect again without being asked: reconnectDelay ms after the end, then after twice the
    // time, up to reconnectInterval.
    property bool autoReconnect: false
    property int reconnectDelay: 250
    property int reconnectInterval: 3000
    // The types are compiled and cannot be made anew: the client has to be started again.
    signal interfaceChanged()

    // The keys come from the device. Without the null prototype an id "__proto__" would write
    // its values into Object.prototype.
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

    // A device that lost power or left the network closes nothing, and TCP notices after
    // minutes. So a quiet link is asked ({t:"ping"}), and given up when no {t:"pong"} comes in
    // time. Not one that knows by itself, and not a device that has never answered one: it does
    // not know the question. idleInterval 0 = never ask.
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

    // A new interval starts a running Timer anew.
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

    // `hash`: of the interface that the proxies are made from. `live` false: the socket is not
    // open yet (started offline, with the interface of the last time). `opts`: those of open(),
    // for reconnect().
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

    // `--serve-web --shared-state`: the state document runs in this process, and the host has
    // put one end of a link to it into this engine. The state is here when the first proxy
    // registers, in time for the first paint.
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

    // "1m" | "2m" | "coded" | "coded/s2" | "coded/s8" | "2m,1m": a promise of {tx, rx}. The
    // device does it, if its --ble-phy-allow lets it: Web Bluetooth has no control of the PHY.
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

    // A WebSocket that is still connecting is replaced; the page of a BLE link sees to it that
    // there is one attempt at a time.
    function reconnect() {
        if (_stale || !_ws || !_url || connected) return;
        attempts++;
        _setState(_everUp ? "reconnecting" : "connecting");
        _ws.open(_url, _opts);
    }

    // Called from the Component.onCompleted of a proxy, when the state has long been sent: it
    // gets the values that were kept.
    function register(id, obj) {
        if (!_proxies[id]) _proxies[id] = [];
        _proxies[id].push(obj);
        var cached = _state[id];
        for (var k in cached) _assign(obj, k, cached[k]);
    }
    function unregister(id, obj) {
        if (_proxies[id])
            _proxies[id] = _proxies[id].filter(function (p) { return p !== obj; });
    }

    // The promise is settled by the {t:"ret"} of that rid.
    function call(id, method, args) {
        var rid = ++_rid;
        var p = new Promise(function (resolve, reject) {
            root._pending[rid] = { resolve: resolve, reject: reject };
        });
        // _failPending() has already run for this end: nothing else would settle it.
        if (_stale || !_ws || !connected) {
            _failOne(rid, _stale ? "device interface changed" : "not connected");
            return p;
        }
        _ws.send(JSON.stringify({ t: "call", rid: rid, id: id, method: method, args: args || [] }));
        return p;
    }

    // The proxy takes the value at once. The device does not send it back, only another value
    // that it ended up with (clamped, rounded, refused).
    function setProp(id, name, value) {
        if (_stale || !_ws || !connected) return;
        _ws.send(JSON.stringify({ t: "set", id: id, name: name, value: value }));
        _apply(id, name, value);
    }

    // A promise that is never settled would keep its caller waiting for good.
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

    // A device with another interface ends the link for good, instead of half fitting. The
    // values stay as they were.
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
