// The state seam's BLE link, device side (plans/027-wui-local-home.md §8.3) —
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
//       adapter: "hci0", name: "qorejs", log: fn, onPeer: function (ws) { ... },
//       phy: "2m"            // optional: ask for this PHY on every link (below)
//   });   // -> Promise (resolves when BlueZ registered service + advert)
//
// PHY (`--ble-phy`): Web Bluetooth has no PHY control and the phone connects
// on 1M, so the device asks for one after each connect (bt.LePhy, raw HCI:
// needs CAP_NET_RAW). `phy` is "1m" | "2m" | "coded", a preference set
// "2m,1m", and for Coded an optional coding "coded/s2" | "coded/s8". The
// link's PHY, when the device can read it, rides the handshake as `phy` and
// shows up page-side as Remote.link.phy.
//
// The central may ask too — the `blephy` control frame, handled HERE and never
// passed to the host (it is link business, not device state):
//   central -> device  {"t":"blephy","want":"coded/s8"}
//   device -> central  {"t":"blephy","tx":"Coded","rx":"Coded"}   on every PHY
//                      change of the link, and as the answer to a request
//                      {"t":"blephy","error":"..."}                a refused one
// `phyAllow` ("1m,2m,coded" by default; --ble-phy-allow / QOREJS_BLE_PHY_ALLOW)
// bounds what a central may ask for; "" refuses every request. It is checked
// BEFORE hello: a PHY only concerns the asking central's own link.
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

    // --- PHY (see header) ---
    var lePhy = new bt.LePhy();
    lePhy.adapter = server.adapter;
    var phyWant = null;   // {phys, coding} or null
    if (opts.phy) {
        var pm = /^([^/]+)(?:\/(s2|s8))?$/i.exec(String(opts.phy));
        phyWant = pm ? { phys: pm[1], coding: pm[2] || "" } : null;
        if (!phyWant) log("⚠ ble: --ble-phy '" + opts.phy + "' not understood (1m, 2m, coded[/s2|/s8], or a set 2m,1m)");
    }
    var phyAllow = String(opts.phyAllow !== undefined ? opts.phyAllow : "1m,2m,coded")
        .toLowerCase().split(",").map(function (x) { return x.trim(); }).filter(Boolean);
    var phyOf = {};       // address -> "1M" | "2M" | "Coded", as last seen
    var phyAsked = null;  // {address, timer}: a central's request in flight
    var phyReadable = true;
    var phyWarned = false;
    function phyWarn(m) {
        if (phyWarned) return;
        phyWarned = true;
        log("⚠ ble: " + m + (/not permitted/i.test(m) ? " — PHY control needs CAP_NET_RAW (root)" : ""));
    }
    // A control frame straight to the linked central (bypasses the host).
    function control(l, o) {
        if (l && !l.dead && tx.notifying) {
            o.t = "blephy";
            try { l.ws.send(JSON.stringify(o)); } catch (e) {}
        }
    }
    function answerAsk(o) {
        if (!phyAsked) return;
        clearTimeout(phyAsked.timer);
        var l = link && link.address === phyAsked.address ? link : null;
        phyAsked = null;
        control(l, o);
    }
    lePhy.errorOccurred.connect(function (m) {
        phyWarn(m);
        answerAsk({ error: m });
    });
    lePhy.updated.connect(function (address, ptx, prx, status) {
        var who = address || (link ? link.address : "?");
        if (status !== 0) {
            // 0x2A Different Transaction Collision: the phone runs its own LL
            // procedures for ~25 s after a connect (phone check, 2026-11-02) —
            // try again shortly, a few times.
            if (status === 0x2a && phyAsked && phyAsked.address === who && phyAsked.tries < 3) {
                phyAsked.tries++;
                log("ble: PHY update for " + who + " collided — retry " + phyAsked.tries);
                var again = phyAsked;
                setTimeout(function () {
                    if (phyAsked === again && !lePhy.request(again.address, again.phys, again.coding))
                        answerAsk({ error: "PHY request not sent" });
                }, 1000);
                return;
            }
            log("ble: PHY update for " + who + " failed (HCI status 0x" + status.toString(16) + ")");
            return answerAsk({ error: "PHY update failed (HCI status 0x" + status.toString(16) +
                                      (status === 0x2a ? ", the phone is busy — try again" : "") + ")" });
        }
        phyOf[who] = ptx === prx ? ptx : ptx + "/" + prx;
        log("ble: " + who + " on PHY tx " + ptx + " / rx " + prx);
        if (phyAsked && phyAsked.address === who) return answerAsk({ tx: ptx, rx: prx });
        if (link && link.address === who) control(link, { tx: ptx, rx: prx });
    });
    // The central's request (the `blephy` frame).
    function phyRequest(l, want) {
        var m = /^([^/]+)(?:\/(s2|s8))?$/i.exec(String(want || ""));
        var bad = !m || m[1].toLowerCase().split(",").some(function (p) {
            return phyAllow.indexOf(p.trim()) < 0;
        });
        if (bad)
            return control(l, { error: "PHY '" + want + "' not allowed here (allowed: " +
                                       (phyAllow.join(",") || "none") + ")" });
        if (phyAsked) answerAsk({ error: "superseded" });
        log("ble: " + l.address + " asks for PHY " + want);
        phyAsked = { address: l.address, phys: m[1], coding: m[2] || "", tries: 0,
                     timer: setTimeout(function () {
            // No PHY Update Complete: the controller kept the PHY (some send
            // none when nothing changes) — answer with what the link is on.
            // Long: a refusal can take seconds, and retries add more.
            delete phyOf[l.address];
            var now = phyNow(l.address);
            answerAsk(now ? { tx: now, rx: now } : { error: "no PHY update from the controller" });
        }, 12000) };
        if (!lePhy.request(l.address, m[1], m[2] || "")) answerAsk({ error: "PHY request not sent" });
    }
    function phyNow(address) {
        if (phyOf[address]) return phyOf[address];
        if (!phyReadable) return "";
        var r = lePhy.read(address);
        if (r.error) {
            if (/not permitted/i.test(r.error)) phyReadable = false;
            return "";
        }
        return (phyOf[address] = r.tx === r.rx ? r.tx : r.tx + "/" + r.rx);
    }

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
        req.resolve(F.info(link.mtu, { phy: phyNow(link.address) }).buffer);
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
        if (text === null) return;
        if (text.indexOf('"blephy"') >= 0) {
            var f = null;
            try { f = JSON.parse(text); } catch (e) {}
            if (f && f.t === "blephy") return phyRequest(l, f.want);
        }
        l.ws.message.emit(text);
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

    // bluetoothd restarting forgets service + advert; both re-register by
    // themselves once it is back (JsBluezObject's Lost state). A linked
    // central went with the old daemon.
    var everUp = false;
    server.registeredChanged.connect(function () {
        if (server.registered) {
            if (everUp) log("ble: bluetoothd back — GATT service registered again");
            everUp = true;
            return;
        }
        if (!server.active) return;
        log("ble: bluetoothd gone — waiting for it to come back");
        if (link) endLink(link, "bluetoothd gone");
    });

    server.connectionChanged.connect(function (address, connected) {
        if (connected) {
            // Ask early: the page discovers services before its handshake
            // read, so the PHY has usually settled when the read lands.
            if (phyWant) lePhy.request(address, phyWant.phys, phyWant.coding);
            return;
        }
        delete phyOf[address];
        if (link && link.address === address) endLink(link, "disconnected");
        readvertise();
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
