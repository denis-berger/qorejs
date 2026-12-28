// Browser tabs of users who are logged in, for checks of whole applications: the client
// lib/web/wui.js on the fake DOM (fake-dom.js), connected to a running `--serve-web`. Who
// somebody is goes in as the web server in front would say it, so the server needs
// QOREJS_TRUSTED_PROXY=127.0.0.1 QOREJS_PROXY_USER_HEADER=X-Remote-User.
//
//   var tabs = require('./fake-tab.js').on("127.0.0.1:4242");
//   var ada = new tabs.Tab("ada", "/");
//   ada.sees(text), ada.click("BUTTON", text), ada.write(id, text)     promises
//   ada.find("H2", text), ada.text(), ada.address()                    as it is now
//   tabs.until(what, function)       a promise of the first value that is not falsy
var Q = require('qore:httpserver');
var Wui = require('../../lib/web/wui.js');
var Dom = require('./fake-dom.js');

exports.on = function (bind) {
    // The WebSocket of a browser in which `user` has logged in.
    function socketOf(user) {
        return function (url) {
            var self = this, ws = new Q.WebSocket(), done = false;
            this.readyState = 0;
            function end(code) {
                if (done) return;
                done = true;
                self.readyState = 3;
                if (self.onclose) self.onclose({ code: code, reason: "" });
            }
            ws.connected.connect(function () { self.readyState = 1; if (self.onopen) self.onopen({}); });
            ws.message.connect(function (t) { if (self.onmessage) self.onmessage({ data: t }); });
            ws.closed.connect(end);
            ws.error.connect(function () { if (self.readyState !== 1) end(1006); });
            this.send = function (t) { ws.send(t); };
            this.close = function (c) { if (!done) ws.close(c || 1000, ""); };
            ws.open(url, { headers: { "Origin": "http://" + bind, "X-Remote-User": user } });
        };
    }
    function until(what, pred) {
        return new Promise(function (resolve, reject) {
            var t0 = Date.now();
            (function tick() {
                var v = null;
                try { v = pred(); } catch (e) {}
                if (v) return resolve(v);
                if (Date.now() - t0 > 5000) return reject(new Error("never: " + what));
                setTimeout(tick, 10);
            })();
        });
    }

    function Tab(user, path) {
        this.user = user;
        this.doc = new Dom.FakeDocument();
        this.win = new Dom.FakeWindow(path);
        this.app = Wui.connect({ url: "ws://" + bind + "/wui", WebSocket: socketOf(user), document: this.doc,
                                 root: this.doc.root, window: this.win, debounce: 20 });
    }
    // What somebody sees: not what is under a `display: none`.
    Tab.prototype.text = function () {
        return (function look(el) {
            if (el.nodeType === 3) return el.data;
            return el.style.display === "none" ? "" : el.childNodes.map(look).join(" ");
        })(this.doc.root);
    };
    Tab.prototype.find = function (tag, text) {
        function shown(el) { for (; el; el = el.parentNode) if (el.style && el.style.display === "none") return false; return true; }
        return Dom.all(this.doc.root, function (el) {
            return el.tagName === tag && shown(el) && (text === undefined || el.text() === text);
        })[0] || null;
    };
    Tab.prototype.sees = function (text) {
        var self = this;
        return until(this.user + " sees '" + text + "' in: " + this.text(), function () { return self.text().indexOf(text) >= 0; });
    };
    Tab.prototype.click = function (tag, text) {
        var self = this;
        return until(this.user + " has " + tag + " '" + text + "'", function () { return self.find(tag, text); }).then(function (el) {
            if (tag === "A") self.doc.root.dispatch("click", { target: el, button: 0 });
            else if (el.listeners.click) el.dispatch("click");
            else {                                      // the submit button of a form
                while (el.tagName !== "FORM") el = el.parentNode;
                el.dispatch("submit");
            }
        });
    };
    Tab.prototype.write = function (id, text) {
        var self = this;
        return until(this.user + " has a field " + id, function () {
            return Dom.all(self.doc.root, function (el) { return el.getAttribute("id") === id; })[0];
        }).then(function (el) { el.value = text; el.dispatch("input"); });
    };
    Tab.prototype.address = function () { return this.win.location.pathname + this.win.location.search; };

    return { Tab: Tab, until: until };
};
