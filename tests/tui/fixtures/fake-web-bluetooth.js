// A navigator.bluetooth for test-wasm-ble.sh. The page (wui-wasm.html, ?ws=ble:) talks to a GATT
// server whose other end is the WebSocket of `--serve-state`; the frames are those of
// lib/ble-frames.js. As in Chrome, a second operation while one runs is an error; as on the
// device, reading RX before the subscription is refused.
//
// window.__fakeBle: { ws: <device ws url>, mtu, writes, maxChunk, drop() }.
(function () {
    var BF = window.QoreBleFrames;
    var cfg = window.__fakeBle = window.__fakeBle || {};
    cfg.mtu = cfg.mtu || 64;
    cfg.writes = 0;
    cfg.maxChunk = 0;
    cfg.overlap = 0;
    var listeners = {}, notifyFns = [], busy = false, sock = null, subscribed = false;
    var enc = null, dec = null, early = [];
    // The real device links a central on its RX read and only then sends;
    // this socket's device talks at once, so hold its frames until then.
    function down(text) {
        if (!subscribed || !enc) { early.push(text); return; }
        enc.encode(text, BF.payloadMax(cfg.mtu)).forEach(function (c) {
            var dv = new DataView(c.buffer);
            notifyFns.forEach(function (fn) { fn({ target: { value: dv } }); });
        });
    }

    function op(fn) {
        if (busy) { cfg.overlap++; return Promise.reject(new Error("GATT operation already in progress.")); }
        busy = true;
        return new Promise(function (resolve) { setTimeout(resolve, 2); }).then(function () {
            busy = false;
            return fn();
        }, function (e) { busy = false; throw e; });
    }

    var rx = {
        uuid: BF.UUID.rx,
        readValue: function () {
            return op(function () {
                if (!subscribed) throw new Error("NotPermitted: subscribe to TX first");
                enc = new BF.Encoder();
                dec = new BF.Decoder();
                setTimeout(function () { early.splice(0).forEach(down); }, 0);
                return new DataView(BF.info(cfg.mtu).buffer);
            });
        },
        writeValueWithoutResponse: function (chunk) {
            return op(function () {
                var b = new Uint8Array(chunk.buffer || chunk, chunk.byteOffset || 0, chunk.byteLength);
                cfg.writes++;
                cfg.maxChunk = Math.max(cfg.maxChunk, b.length);
                if (b.length > cfg.mtu - 3) throw new Error("write over mtu - 3");
                var text = dec.push(b);
                if (text !== null) sock.send(text);
            });
        }
    };
    var tx = {
        uuid: BF.UUID.tx,
        addEventListener: function (type, fn) { if (type === "characteristicvaluechanged") notifyFns.push(fn); },
        startNotifications: function () {
            return op(function () { subscribed = true; return tx; });
        }
    };
    var service = {
        getCharacteristic: function (u) {
            return Promise.resolve(u === BF.UUID.rx ? rx : u === BF.UUID.tx ? tx : null);
        }
    };
    var device = {
        name: "qorejs",
        addEventListener: function (type, fn) { (listeners[type] = listeners[type] || []).push(fn); },
        gatt: {
            connected: false,
            connect: function () {
                return new Promise(function (resolve, reject) {
                    sock = new WebSocket(cfg.ws);
                    sock.onopen = function () { device.gatt.connected = true; resolve(server); };
                    sock.onerror = function () { reject(new Error("fake GATT: device unreachable")); };
                    sock.onmessage = function (ev) { down(String(ev.data)); };
                    sock.onclose = function () { gone(); };
                });
            },
            disconnect: function () { if (sock) sock.close(); gone(); }
        }
    };
    var server = { getPrimaryService: function (u) {
        return u === BF.UUID.service ? Promise.resolve(service) : Promise.reject(new Error("no service"));
    } };
    function gone() {
        if (!device.gatt.connected) return;
        device.gatt.connected = false;
        subscribed = false;
        enc = dec = null;
        early = [];
        notifyFns = [];
        (listeners.gattserverdisconnected || []).forEach(function (fn) { fn({}); });
    }
    cfg.drop = function () { if (sock) sock.close(); };

    var fake = {
        requestDevice: function (opts) {
            var f = opts && opts.filters && opts.filters[0];
            if (!f || !f.services || f.services[0] !== BF.UUID.service)
                return Promise.reject(new Error("fake: chooser filter does not name the seam service"));
            cfg.chosen = true;
            return Promise.resolve(device);
        }
    };
    Object.defineProperty(navigator, "bluetooth", { value: fake, configurable: true });
})();
