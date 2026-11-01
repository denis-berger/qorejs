// The state seam's BLE link, device side (plans/wui-local-home.md §8.3) —
// embedded (qrc:/qorejs/ble-seam.js), used by serve-state-host.js for
// `--serve-state <doc> --ble[=hciN]`.
//
// One GATT service (lib/ble-frames.js UUID) with two characteristics over
// BlueZ D-Bus (qore:bluetooth GattServer):
//   RX  read + write + write-without-response   central -> device
//       a read is the link-up handshake: it answers {"v":1,"mtu":N}
//   TX  notify                                  device -> central
// Frames are chunked with lib/ble-frames.js. Each linked central is handed to
// onPeer() as a duck-typed WebSocket — send(text), close(code, reason),
// peerAddress(), and `message` / `closed` with connect/disconnect — so the
// host serves it exactly like a WebSocket peer.
//
// ONE central at a time: BlueZ sends a TX notification to every subscribed
// central (D-Bus has no per-device notify), so a second central that reads or
// writes RX while one is linked is refused and disconnected. A central that
// reads RX again starts a fresh link (its page reloaded) — the old one closes.
//
//   var link = require(':/qorejs/ble-seam.js').serve({
//       adapter: "hci0", name: "qorejs", log: fn, onPeer: function (ws) { ... }
//   });   // -> Promise (resolves when BlueZ registered service + advert)
var bt = require('qore:bluetooth');
var dbus = require('qore:dbus');
var F = require(':/qorejs/ble-frames.js');

// A signal look-alike for the duck-typed socket: the host only connects and
// disconnects handlers.
function Signal() { this._fns = []; }
Signal.prototype.connect = function (fn) { this._fns.push(fn); };
Signal.prototype.disconnect = function (fn) {
    var i = this._fns.indexOf(fn);
    if (i >= 0) this._fns.splice(i, 1);
};
Signal.prototype.emit = function () {
    var args = arguments;
    this._fns.slice().forEach(function (fn) { fn.apply(null, args); });
};

function serve(opts) {
    var log = opts.log || function () {};
    var busName = opts.bus || "system";
    var server = new bt.GattServer();
    server.adapter = opts.adapter || "hci0";
    server.bus = busName;
    var svc = new bt.GattService();
    svc.uuid = F.UUID.service;
    var rx = new bt.GattCharacteristic();
    rx.uuid = F.UUID.rx;
    rx.flags = ["read", "write", "write-without-response"];
    var tx = new bt.GattCharacteristic();
    tx.uuid = F.UUID.tx;
    tx.flags = ["notify"];
    svc.addCharacteristic(rx);
    svc.addCharacteristic(tx);
    server.addService(svc);

    // Legacy 1M connectable advert: flags + the 128-bit service UUID + the
    // name must fit 31 bytes, so the name is kept to 8 characters.
    var adv = null;
    if (opts.advertise !== false) {
        adv = new bt.LEAdvertisement();
        adv.adapter = server.adapter;
        adv.bus = busName;
        adv.type = "peripheral";
        adv.serviceUuids = [F.UUID.service];
        adv.localName = String(opts.name || "qorejs").slice(0, 8);
    }

    var link = null;      // the linked central: { path, address, mtu, enc, dec, ws, dead }

    function addressOf(path) {
        var m = /\/dev_([0-9A-Fa-f_]+)$/.exec(path || "");
        return m ? m[1].replace(/_/g, ":") : "?";
    }

    // Device1.Disconnect, after `delay` ms (lets a last error frame go out).
    function disconnect(path, delay) {
        setTimeout(function () {
            var dev = new dbus.QDBusInterface("org.bluez", path, "org.bluez.Device1", busName);
            dev.callAsync("Disconnect", [], function (reply, err) {
                if (err) log("ble: disconnect " + addressOf(path) + ": " + err);
            }, "");
        }, delay || 0);
    }

    // The single exit of a link: from a disconnect, an unsubscribe, a framing
    // error, a fresh handshake, or the host's close().
    function endLink(l, why) {
        if (l.dead) return;
        l.dead = true;
        if (link === l) link = null;
        log("ble: link to " + l.address + " closed (" + why + ")");
        l.ws.closed.emit(1000, why);
    }

    function newLink(path, mtu) {
        var l = { path: path, address: addressOf(path), mtu: mtu || 23,
                  enc: new F.Encoder(), dec: new F.Decoder(), dead: false };
        l.ws = {
            message: new Signal(),
            closed: new Signal(),
            connected: new Signal(),        // never emits: a link is up when handed over
            error: new Signal(),
            peerAddress: function () { return "ble:" + l.address; },
            send: function (text) {
                if (l.dead) throw new Error("BLE link closed");
                if (!tx.notifying) throw new Error("BLE central not subscribed");
                l.enc.encode(text, F.payloadMax(l.mtu)).forEach(function (c) {
                    tx.notify(c.buffer);
                });
            },
            close: function (code, reason) {
                if (l.dead) return;
                endLink(l, reason || "closed by host");
                disconnect(l.path, 300);
            }
        };
        return l;
    }

    // A second central touching the seam: refuse and drop it (see header).
    function foreign(req) {
        if (!link || link.path === req.device) return false;
        log("ble: refused " + req.address + " — linked to " + link.address);
        req.reject("NotPermitted", "another central is linked");
        disconnect(req.device, 0);
        return true;
    }

    rx.readRequested.connect(function (req) {
        if (foreign(req)) return;
        if (!tx.notifying) {
            // Order matters: the host may send at once (an error frame, or
            // everything on a no-authz host) — the central subscribes first.
            req.reject("NotPermitted", "subscribe to TX before the handshake");
            return;
        }
        if (link) endLink(link, "fresh handshake");
        link = newLink(req.device, req.mtu);
        log("ble: link from " + link.address + " (mtu " + link.mtu + ")");
        req.resolve(F.info(link.mtu).buffer);
        opts.onPeer(link.ws);
    });

    rx.writeRequested.connect(function (req) {
        if (foreign(req)) return;
        var l = link;
        if (!l) {
            req.reject("NotPermitted", "read RX (handshake) first");
            return;
        }
        if (req.mtu) l.mtu = req.mtu;
        var text;
        try {
            text = l.dec.push(req.value);
        } catch (e) {
            req.reject("Failed", String(e.message || e));
            l.ws.close(1002, String(e.message || e));
            return;
        }
        req.resolve();
        if (text !== null) l.ws.message.emit(text);
    });

    tx.notifyingChanged.connect(function () {
        if (!tx.notifying && link) endLink(link, "unsubscribed");
    });

    // A central connecting stops the controller's connectable advert, and
    // BlueZ 5.82 does not restart it when the central goes: the instance
    // stays registered but is off air, so the seam is invisible until the
    // process restarts (phone check, 2026-11-01). Cycle the advertisement
    // after every disconnect; JsBluezObject re-registers once the async
    // unregister finishes. A failed re-register (the BlueZ 5.82 race noted in
    // lib/bluez-advertisement.js) is retried once.
    var readvertRetried = false;
    function readvertise() {
        if (!adv || !adv.active) return;
        adv.active = false;
        adv.active = true;
    }
    if (adv) {
        adv.errorOccurred.connect(function (m) {
            log("ble: advertisement: " + m);
            if (readvertRetried) return;
            readvertRetried = true;
            setTimeout(function () { adv.active = true; }, 1000);
        });
        adv.registeredChanged.connect(function () {
            if (adv.registered) readvertRetried = false;
        });
    }

    server.connectionChanged.connect(function (address, connected) {
        if (!connected && link && link.address === address) endLink(link, "disconnected");
        if (!connected) readvertise();
    });

    function activate(obj, what) {
        return new Promise(function (resolve, reject) {
            function done() {
                if (!obj.registered) return;
                obj.registeredChanged.disconnect(done);
                obj.errorOccurred.disconnect(failed);
                resolve();
            }
            function failed(m) {
                obj.registeredChanged.disconnect(done);
                obj.errorOccurred.disconnect(failed);
                reject(new Error(what + ": " + m));
            }
            obj.registeredChanged.connect(done);
            obj.errorOccurred.connect(failed);
            obj.active = true;
        });
    }

    var ready = activate(server, "GATT service").then(function () {
        return adv ? activate(adv, "advertisement") : null;
    });
    return {
        ready: ready,
        server: server, rx: rx, tx: tx, advertisement: adv,
        linked: function () { return link ? link.address : ""; }
    };
}

module.exports = { serve: serve, Signal: Signal };
