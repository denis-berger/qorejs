// The BLE link of the state seam, device side (plans/027-wui-local-home.md §8.3), for
// `--serve-state <doc> --ble[=hciN]`.
//
// One GATT service (UUID in lib/ble-frames.js, which also cuts the frames into chunks):
//   RX  read + write + write-without-response   central -> device
//       a read is the handshake that brings the link up: {"v":1,"mtu":N}
//   TX  notify                                  device -> central
// A linked central is handed to onPeer() with as much of a WebSocket as the host uses: send(text),
// close(code, reason), peerAddress(), and `message` / `closed` with connect() and disconnect().
//
// ONE central at a time: BlueZ sends a notification to every central that has subscribed. Another
// one that reads or writes RX is disconnected. The linked one starts anew when it reads RX again
// (its page was reloaded).
//
//   var link = require(':/qorejs/ble-seam.js').serve({
//       adapter: "hci0", name: "qorejs", log: fn, onPeer: function (ws) { ... },
//       phy: "2m", phyAllow: "1m,2m,coded"      // optional
//   });   // link.ready: a Promise, settled when BlueZ has service and advertisement
//
// PHY: Web Bluetooth cannot choose one and a phone connects on 1M, so the device asks, after each
// connect, for `phy` (bt.LePhy: raw HCI, needs CAP_NET_RAW): "1m", "2m", "coded", a set "2m,1m", or
// with a coding "coded/s2", "coded/s8". What the link has is in the handshake as `phy`.
//
// The central may ask for one too, with a frame that is answered here and never gets to the host:
//   central -> device  {"t":"blephy","want":"coded/s8"}
//   device -> central  {"t":"blephy","tx":"Coded","rx":"Coded"}   the answer, and on every change
//                      {"t":"blephy","error":"..."}               refused
// `phyAllow` is what it may ask for, "" for nothing. It need not have said hello: it is about its
// own link only.
var bt = require('qore:bluetooth');
var dbus = require('qore:dbus');
var F = require(':/qorejs/ble-frames.js');

// As much of a signal as the host uses.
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

    // An advertisement on 1M has 31 bytes: the flags, the 128-bit UUID and 8 characters of the name.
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
    // To the central itself, not through the host.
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
            // 0x2A Different Transaction Collision: the phone runs procedures of its own for about
            // 25 s after it has connected.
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
    // The `blephy` frame of the central.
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
            // No PHY Update Complete: some controllers send none when nothing changes. The answer is
            // what the link has. Late, because a refusal and the retries can take seconds.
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

    // After `delay` ms, so that a last error frame gets out.
    function disconnect(path, delay) {
        setTimeout(function () {
            var dev = new dbus.QDBusInterface("org.bluez", path, "org.bluez.Device1", busName);
            dev.callAsync("Disconnect", [], function (reply, err) {
                if (err) log("ble: disconnect " + addressOf(path) + ": " + err);
            }, "");
        }, delay || 0);
    }

    // The only end of a link.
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

    // Is it another central than the linked one? Then it is refused.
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
            // The host may send at once, so the central has to subscribe first.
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

    // A central that connects stops the advertisement, and BlueZ 5.82 does not start it again when it
    // goes: nobody would find the device any more. So it is registered anew after every link, and
    // once more if that fails (a race in BlueZ, see lib/bluez-advertisement.js).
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

    // When bluetoothd restarts, both register again by themselves. A linked central is gone.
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
            // At once: the page looks for the services first, and then finds the new PHY in the
            // handshake.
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
