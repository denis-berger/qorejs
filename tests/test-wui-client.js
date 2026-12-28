// The browser side (lib/web/wui.js, device-client.js, capabilities.js) without a
// server: frames are fed in by hand, the DOM is tui/fake-dom.js. One case per rule
// that a run against a real server cannot force (plans/030-global-review.md,
// slice 5). `qorejs test-wui-client.js <case>...` runs some of them.
var Dom = require("./tui/fake-dom.js");
var Wui = require("../lib/web/wui.js");
var DeviceClient = require("../lib/web/device-client.js");

function read(path) {
    var f = new QFile(__dirname + "/" + path);
    if (!f.open(QIODevice.ReadOnly)) throw new Error("cannot read " + path);
    var text = String(f.readAll());
    f.close();
    return text;
}
var SCHEMA = JSON.parse(read("../lib/wui/wui-schema.json"));

function is(got, want, what) {
    var g = typeof got === "string" ? got : JSON.stringify(got), w = typeof want === "string" ? want : JSON.stringify(want);
    if (g !== w) throw new Error(what + ": got " + g + ", want " + w);
}
function later(ms) { return new Promise(function (r) { setTimeout(r, ms || 0); }); }

// --- the server's end of the socket ---------------------------------------------
var sockets = [];
function Socket(url) { this.url = url; this.sent = []; this.closedWith = null; sockets.push(this); }
Socket.prototype.send = function (t) { this.sent.push(JSON.parse(t)); };
Socket.prototype.close = function (code) { this.closedWith = code; };
Socket.prototype.rx = function (f) { this.onmessage({ data: JSON.stringify(f) }); };
Socket.prototype.die = function (code) { this.onclose({ code: code || 1006 }); };
Socket.prototype.take = function () { var s = this.sent; this.sent = []; return s; };
// What the page said since the last call, short: "value=x", "checked=true", "clicked".
Socket.prototype.said = function () {
    return this.take().filter(function (f) { return f.t !== "ping" && f.t !== "env"; }).map(function (f) {
        return f.t === "set" ? f.id + "." + f.name + "=" + f.value
             : f.t === "ev" ? f.id + "." + f.name
             : f.t === "loc" ? "loc " + f.href : f.t;
    }).join(" ");
};
function last() { return sockets[sockets.length - 1]; }

// An HTTP answer for every request, or none (0).
var httpStatus = 0, httpHeld = null, httpBody = "{}";
function Http() {}
Http.prototype = {
    open: function (m, url) { this.url = url; }, setRequestHeader: function () {},
    send: function () {
        var self = this, done = function () { self.readyState = 4; self.status = httpStatus; self.responseText = httpBody; self.onreadystatechange(); };
        if (httpHeld) httpHeld.push(done); else setTimeout(done, 0);
    }
};

var apps = [];
function page(more) {
    Dom.blurAll();
    var doc = new Dom.FakeDocument(), win = new Dom.FakeWindow((more || {}).href || "/");
    var o = { url: "ws://device/wui", WebSocket: Socket, XMLHttpRequest: Http, document: doc, root: doc.root,
              window: win, minDelay: 1, maxDelay: 4, debounce: 5, idle: 0 };
    for (var k in (more || {})) o[k] = more[k];
    var app = new Wui.App(o);
    app.doc = doc;
    apps.push(app);
    return app.open();
}
function ins(id, tag, parent, index, props, listen, more) {
    var f = { t: "ins", id: id, tag: tag, parent: parent, index: index, props: props || {} };
    if (listen) f.listen = listen;
    for (var k in (more || {})) f[k] = more[k];
    return f;
}
var PAGE = ins(1, "page", 0, 0);
function dump(nodes, resumed) {
    var ws = last();
    begin(resumed);
    nodes.forEach(function (f) { ws.rx(f); });
    ws.rx({ t: "ready" });
    return ws;
}
function begin(resumed) {
    [{ t: "session", id: "s1", resumed: !!resumed }, { t: "schema", schema: SCHEMA }, { t: "env" }, { t: "reset" }]
        .forEach(function (f) { last().rx(f); });
    return last();
}
function redial() {
    var old = last();
    old.die();
    return later(20).then(function () {
        if (last() === old) throw new Error("not dialled again");
    });
}
function el(app, id) { return app.nodes[id].el; }
function type(e, text) { e.value = text; e.fire("input"); }

var cases = {
    // --- what the user did, and nothing else, is sent again ---------------------------
    "the browser's own form of a value is no edit": function () {
        var nodes = [PAGE, ins(2, "input", 1, 0, { type: "range", step: 10, value: "37" })];
        var app = page(), ws = dump(nodes);
        is(el(app, 2).value, "40", "shown");
        return redial().then(function () { is(dump(nodes, true).said(), "", "sent after the reconnect"); });
    },
    "an edit the server did not get": function () {
        var nodes = [PAGE, ins(2, "input", 1, 0, { value: "abc" }), ins(3, "input", 1, 1, { value: "x" })];
        var app = page();
        dump(nodes);
        type(el(app, 2), ""); type(el(app, 3), "mine");
        return redial().then(function () {
            var again = [PAGE, nodes[1], ins(3, "input", 1, 1, { value: "server" }, null, { epochs: { value: 4 } })];
            is(dump(again, true).said(), "2.value=", "sent again");
            is(el(app, 2).value + "|" + el(app, 3).value, "|server", "shown: the edit, and the server's later write");
        });
    },
    "typing while the dump comes in": function () {
        var nodes = [PAGE, ins(2, "input", 1, 0, { value: "x" })], app = page();
        dump(nodes);
        return redial().then(function () {
            var field = el(app, 2), ws = begin(true);
            type(field, "xab");
            nodes.forEach(function (f) { ws.rx(f); });
            ws.rx({ t: "ready" });
            is(el(app, 2).value, "xab", "field");
            is(ws.said(), "2.value=xab", "sent");
        });
    },
    "typing before the script ran": function () {
        var doc = new Dom.FakeDocument(), nodes = [], html = [];
        [["abc", "abcd"], ["same", "same"]].forEach(function (v, i) {
            var e = doc.createElement("input");
            e.setAttribute("data-wid", i + 2);
            e.setAttribute("value", v[0]);
            e.value = v[1];
            doc.root.appendChild(e);
            nodes.push(ins(i + 2, "input", 1, i, { value: v[0] }));
        });
        var app = page({ document: doc, root: doc.root, boot: { ssr: true, session: "s1", state: { schema: SCHEMA, nodes: [PAGE].concat(nodes) } } });
        is(el(app, 2).value, "abcd", "kept");
        is(dump([PAGE].concat(nodes), true).said(), "2.value=abcd", "sent");
    },
    "another viewer's edit is not overwritten by an old one": function () {
        var nodes = [PAGE, ins(2, "input", 1, 0, { value: "a" })], app = page({ idle: 30, answer: 1000 });
        var ws = dump(nodes);
        ws.rx({ t: "pong" });
        type(el(app, 2), "mine");
        ws.rx({ t: "prop", id: 2, name: "value", value: "theirs" });
        is(el(app, 2).value, "mine", "still typing");
        return later(60).then(function () {
            is(ws.take().filter(function (f) { return f.t !== "env"; }).map(function (f) { return f.t; }).join(), "ping,set,ping", "asked after the edit");
            ws.rx({ t: "pong" });
            return redial();
        }).then(function () {
            is(dump([PAGE, ins(2, "input", 1, 0, { value: "theirs" })], true).said(), "", "nothing sent");
            is(el(app, 2).value, "theirs", "shown");
        });
    },

    // --- form controls -------------------------------------------------------------
    "select": function () {
        var app = page(), opt = function (id, i, v) { return ins(id, "option", 2, i, { value: v, text: v }); };
        var ws = dump([PAGE, ins(2, "select", 1, 0, { value: "c" }), opt(3, 0, "a"), opt(4, 1, "b"),
                       ins(5, "select", 1, 1), ins(6, "option", 5, 0, { value: "x" }),
                       ins(7, "select", 1, 2, { value: "g2" }), ins(8, "optgroup", 7, 0),
                       ins(9, "option", 8, 0, { value: "g1" }), ins(10, "option", 8, 1, { value: "g2" })]);
        is(el(app, 2).value, "", "a value no option has");
        is(el(app, 5).value, "", "no value");
        is(el(app, 7).value, "g2", "in a group");
        ws.rx(opt(11, 2, "c"));
        is(el(app, 2).value, "c", "its option came");
        el(app, 2).value = "b"; el(app, 2).fire("change");
        ws.rx({ t: "prop", id: 3, name: "value", value: "z" });
        is(el(app, 2).value, "b", "another option changed");
        ws.rx({ t: "rm", id: 4 });
        is(el(app, 2).value, "", "its option went");
        is(ws.said(), "2.value=b", "sent");
    },
    "radio buttons": function () {
        var app = page(), radio = function (id, on) { return ins(id, "input", 1, id - 2, { type: "radio", name: "g", checked: on }, null); };
        var ws = dump([PAGE, radio(2, true), radio(3, false)]);
        el(app, 3).fire("click");
        is(ws.said(), "2.checked=false 3.checked=true", "the one turned off, too");
        el(app, 2).fire("click");
        is(ws.said(), "3.checked=false 2.checked=true", "and back");
    },
    "a value and the scale it is on": function () {
        var app = page(), ws = dump([PAGE, ins(2, "input", 1, 0, { type: "range", value: "150", max: 200 })]);
        is(el(app, 2).value, "150", "value before max");
        ws.rx({ t: "prop", id: 2, name: "max", value: 120 });
        is(el(app, 2).value, "120", "a smaller scale");
        ws.rx({ t: "prop", id: 2, name: "max", value: 200 });
        is(el(app, 2).value, "150", "the larger one again");
    },

    // --- events ----------------------------------------------------------------------
    "controls in a clickable element": function () {
        var app = page();
        var ws = dump([PAGE, ins(2, "div", 1, 0, {}, ["clicked"]), ins(3, "input", 2, 0, { type: "checkbox" }),
                       ins(4, "a", 2, 1, { href: "#/x" }), ins(5, "span", 4, 0), ins(6, "span", 2, 2),
                       ins(7, "input", 1, 1, { type: "checkbox" }, ["clicked"]), ins(8, "a", 1, 2, { href: "#/y" }, ["clicked"])]);
        el(app, 3).fire("click");
        is(el(app, 3).checked, true, "a checkbox in it");
        is(ws.said(), "3.checked=true 2.clicked", "its tick is there before the click");
        is(el(app, 5).fire("click").defaultPrevented, false, "a link in it");
        is(el(app, 6).fire("click").defaultPrevented, true, "its own click");
        ws.said();
        el(app, 7).fire("click");
        is(el(app, 7).checked + " " + ws.said(), "true 7.checked=true 7.clicked", "a checkbox with a handler");
        is(el(app, 8).fire("click").defaultPrevented, true, "a link with a handler");
        ws.said();
        var label = app.doc.createElement("label");
        label.control = el(app, 3);
        el(app, 2).appendChild(label);
        label.fire("click"); el(app, 3).fire("click");
        return later(10).then(function () { is(ws.said(), "3.checked=false 2.clicked", "one click on a label"); });
    },
    "a cancelled tick": function () {
        var app = page(), ws = dump([PAGE, ins(2, "input", 1, 0, { type: "checkbox" }, ["clicked"])]);
        el(app, 2).addEventListener("click", function (e) { e.preventDefault(); });
        el(app, 2).fire("click");
        return later(10).then(function () {
            is(el(app, 2).checked + " " + ws.said(), "false 2.checked=true 2.clicked 2.checked=false", "taken back");
        });
    },
    "Enter that picks a word": function () {
        var app = page(), ws = dump([PAGE, ins(2, "input", 1, 0, {}, ["enterPressed"])]), i = el(app, 2);
        is(i.fire("keydown", { key: "Enter", isComposing: true }).defaultPrevented, false, "left alone");
        i.fire("keydown", { key: "Enter", keyCode: 229 });
        is(ws.said(), "", "not sent");
        i.fire("keydown", { key: "Enter", keyCode: 13 });
        is(ws.said(), "2.enterPressed", "a real one");
    },

    // --- the tree --------------------------------------------------------------------
    "a new session keeps nothing of the old page": function () {
        var app = page();
        dump([ins(1, "page", 0, 0, { title: "old", classes: ["dark"], css: { color: "red" }, attrs: { "data-x": 1 } }, ["clicked"])]);
        return redial().then(function () {
            var ws = dump([ins(1, "page", 0, 0, {}, ["clicked"])]);
            is([app.doc.title, app.root.className, app.root.style.color || "", app.root.getAttribute("data-x")], ["", "", "", null], "root");
            app.root.fire("click");
            is(ws.said(), "1.clicked", "one click");
        });
    },
    "what a browser refuses costs one property": function () {
        var app = page();
        dump([PAGE, ins(2, "p", 1, 0, { attrs: { "no good": 1, lang: "de" } }), ins(3, "p", 1, 1, { text: "after" })]);
        is(app.status + " " + el(app, 2).getAttribute("lang") + " " + el(app, 3).text(), "open de after", "the rest");
    },
    "html stays before the children": function () {
        var app = page(), nodes = [PAGE, ins(2, "div", 1, 0, { html: "<i>one</i>" }), ins(3, "b", 2, 0, { text: "kid" })];
        dump(nodes);
        return redial().then(function () {
            dump([PAGE, ins(2, "div", 1, 0, { html: "<i>two</i>" }), nodes[2]], true);
            is(el(app, 2).childNodes.map(function (n) { return n.tagName + ":" + n.text(); }), ["I:two", "B:kid"], "order");
        });
    },
    "a custom property": function () {
        var app = page(), ws = dump([PAGE, ins(2, "div", 1, 0, { css: { "--Accent": "red", width: "1px" } })]);
        var set = [], style = el(app, 2).style;
        is(style["--Accent"], "red", "set");
        Object.defineProperty(style, "setProperty", { value: function (k, v) { set.push(k + ":" + v); } });
        ws.rx({ t: "prop", id: 2, name: "css", value: { "--b": 2 } });
        is(set, ["--Accent:", "--b:2"], "through setProperty");
    },
    "sanitizer": function () {
        var doc = new Dom.FakeDocument();
        var show = function (html) {
            return Wui.sanitize(doc, html).map(function f(n) {
                if (n.nodeType === 3) return n.data;
                var a = Object.keys(n.attributes).map(function (k) { return " " + k + "=" + n.attributes[k]; }).join("");
                return "[" + n.tagName.toLowerCase() + a + "|" + n.childNodes.map(f).join("") + "]";
            }).join("");
        };
        is(show("a <b>b<i>c</b>d</i> <script>x</script >e<!-- f -->g"), "a [b|b[i|c]]d eg", "nesting, dropped content");
        is(show("<a href='javascript:x' title=\"1 > 0\" onclick=x>l</a> 1 < 2 <b"), "[a title=1 > 0|l] 1 < 2 <b", "attributes, text");
        is(show("<a href=\"java&#115;cript:x\">l</a><a HREF=/x>m</a><img src=x>"), "[a|l][a href=/x|m]", "links");
        ["<b ", "<b a", "<!--", "<script>", "<a href='", "</b", "<b><i>"].forEach(function (p) {
            var t0 = Date.now(), s = new Array(Math.ceil(20000 / p.length)).join(p);
            Wui.sanitize(doc, s);
            if (Date.now() - t0 > 2000) throw new Error("20 KB of '" + p + "' took " + (Date.now() - t0) + " ms");
        });
    },

    // --- hidden page, scripts -----------------------------------------------------------
    "a hidden page": function () {
        var win = new Dom.FakeWindow("/"), frames = [], ran = [];
        win.requestAnimationFrame = function (f) { frames.push(f); };
        Wui.hook("test.hidden", { mounted: function () { ran.push("mounted"); }, received: function (n) { ran.push(n); } });
        var app = page({ window: win });
        app.doc.setVisible(false);
        var ws = dump([PAGE, ins(2, "div", 1, 0, { hook: "test.hidden" })]);
        ws.rx({ t: "push", id: 2, name: "alarm" });
        return later(10).then(function () {
            is(ran, ["mounted", "alarm"], "without a frame");
            app.doc.setVisible(true);
            ws.rx(ins(3, "div", 1, 1, { hook: "test.hidden" }));
            is(frames.length, 1, "a visible page waits for its frame");
            app.doc.setVisible(false);
            return later(10);
        }).then(function () {
            is(ran.length, 3, "hidden while it waited");
            frames[0]();
            is(ran.length, 3, "and only once");
        });
    },
    "a script that did not load": function () {
        var app = page(), tags = function () { return Dom.all(app.doc.head, function (e) { return e.tagName === "SCRIPT"; }); };
        dump([ins(1, "page", 0, 0, { scripts: ["/a.js"] })]);
        tags()[0].dispatch("error");
        is(tags().length, 0, "taken out");
        return later(20).then(function () {
            is(tags().length, 1, "asked for again");
            tags()[0].dispatch("load");
            return later(20);
        }).then(function () { is(tags().length, 1, "and then no more"); });
    },

    "a page that is not at the root of the app": function () {
        var app = page({ asset: function (url) { return "ex/" + url; } });
        dump([ins(1, "page", 0, 0, { scripts: ["a.js"], stylesheets: ["a.css"] })]);
        var head = Dom.all(app.doc.head, function (e) { return e.tagName === "SCRIPT" || e.tagName === "LINK"; });
        is(head.map(function (e) { return e.getAttribute("src") || e.getAttribute("href"); }).sort(), ["ex/a.css", "ex/a.js"], "where they are");
        last().rx({ t: "prop", id: 1, name: "stylesheets", value: ["a.css", "b.css"] });
        is(Dom.all(app.doc.head, function (e) { return e.tagName === "LINK"; }).length, 2, "each once");
    },

    // --- the connection -----------------------------------------------------------------
    "a server that is gone": function () {
        var app = page({ idle: 20, answer: 20 }), ws = dump([PAGE]), n = sockets.length;
        is(ws.take().map(function (f) { return f.t; }).join(), "env,ping", "asked at the start");
        return later(70).then(function () {
            is(app.status + " " + ws.take().length, "open 0", "one that does not know the question");
            ws.rx({ t: "pong" });
            return later(10);
        }).then(function () {
            ws.rx({ t: "prop", id: 1, name: "title", value: "alive" });
            is(ws.take().length, 0, "not while it talks");
            return later(30);
        }).then(function () {
            is(ws.take().map(function (f) { return f.t; }).join(), "ping", "after silence");
            is(app.status, "open", "until the answer is due");
            return later(60);
        }).then(function () {
            is(sockets.length > n && ws.closedWith !== null, true, "given up, dialled again");
            // Now an older version is there.
            var old = dump([PAGE], true);
            return later(70).then(function () { is(app.status + " " + old.closedWith, "open null", "one that no longer answers"); });
        });
    },
    "open() twice, and an old answer": function () {
        var n = sockets.length, app = page();
        app.open();
        is(sockets.length, n + 1, "one socket");
        httpHeld = [];
        last().die();                       // before any frame: asks for the session
        app.close(); app.open();
        is(sockets.length, n + 2, "opened again");
        httpStatus = 401;
        var held = httpHeld;
        httpHeld = null;
        held.forEach(function (f) { f(); });
        return later(10).then(function () {
            is(app.status, "connecting", "the refusal of the old connection");
            is(sockets.length, n + 2, "still one");
        });
    },
    "logout needs the device's word": function () {
        var app = page();
        dump([PAGE]);
        var dev = DeviceClient.connect({ url: "ws://device/device", WebSocket: Socket, XMLHttpRequest: Http, idle: 0 });
        apps.push(dev);
        var refused = function (e) { return e.status; };
        httpStatus = 0;
        return Promise.all([app.logout().catch(refused), dev.logout().catch(refused)]).then(function (r) {
            is(r, [0, 0], "unreachable");
            is(app.status, "open", "still logged in");
            httpStatus = 200;
            return Promise.all([app.logout(), dev.logout()]);
        }).then(function () { is(app.status + " " + dev.status, "unauthorized unauthorized", "logged out"); });
    },
    "moved between env and ready": function () {
        var win = new Dom.FakeWindow("/#/a", 1000), ws;
        page({ window: win });
        ws = begin();
        ws.rx({ t: "env", route: "hash", media: ["(max-width: 600px)"] });
        ws.take();
        win.followHash("#/b"); win.resize(500);
        ws.rx(PAGE); ws.rx({ t: "ready" });
        is(ws.said(), "loc /#/b bp", "told at ready");
        ws.rx({ t: "env", media: ["(max-width: 300px)"] });
        ws.take();
        win.resize(700);
        is(ws.said(), "", "a breakpoint of the old list");
    },
    "the device client": function () {
        var dev = DeviceClient.connect({ url: "ws://device/device", WebSocket: Socket, XMLHttpRequest: Http,
                                         idle: 20, answer: 20, minDelay: 1, maxDelay: 4 });
        apps.push(dev);
        dev.open();
        var ws = last(), n = sockets.length;
        var hello = function () { last().rx({ t: "iface", hash: "h", iface: { properties: [], signals: [], methods: [], enums: [] } }); last().rx({ t: "dump", props: {} }); };
        hello();
        is(ws.take().map(function (f) { return f.t; }).join(), "ping", "asked at the start");
        return later(70).then(function () {
            is(dev.status + " " + ws.take().length, "open 0", "a device that does not know the question");
            ws.rx({ t: "pong" });
            return later(80);
        }).then(function () {
            is(ws.take().length, 1, "asked after silence");
            is(sockets.length > n, true, "given up, dialled again");
            hello();
            is(dev.status, "open", "back");
        });
    },

    // --- capabilities ----------------------------------------------------------------------
    "notifications through a service worker": function () {
        var listeners = 0, onMessage = null, tries = 0, sent = null, events = [];
        var N = function () { throw new TypeError("Illegal constructor"); };
        N.permission = "granted";
        var hooks = {}, reg = { active: {}, showNotification: function (t, o) { sent = o.data; return Promise.resolve(); } };
        new Function("window", read("../lib/wui/web/capabilities.js"))({
            Wui: { hook: function (name, def) { hooks[name] = def; } }, isSecureContext: true, Notification: N,
            navigator: { serviceWorker: {
                addEventListener: function (t, fn) { listeners++; onMessage = fn; },
                register: function () { return ++tries === 1 ? Promise.reject({ name: "NetworkError" }) : Promise.resolve(reg); } } }
        });
        var doc = new Dom.FakeDocument(), hook = Object.create(hooks["qore.notification"]);
        hook.el = doc.createElement("span");
        doc.root.appendChild(hook.el);
        hook.emit = function (n, d) { if (n === "_event") events.push(d.name); };
        hook.mounted();
        hook.received("call", { seq: 1, action: "show", args: [{ title: "a" }] });
        return later(10).then(function () {
            hook.received("call", { seq: 2, action: "show", args: [{ title: "b" }] });
            return later(10);
        }).then(function () {
            is(tries + " " + listeners, "2 1", "registered again, listening once");
            var mine = [];
            var ports = [{ postMessage: function (m) { mine.push(m); } }];
            onMessage({ data: { qoreNotification: "click", page: "other", key: sent.key }, ports: ports });
            is(mine, [], "another page's");
            onMessage({ data: { qoreNotification: "click", page: sent.page, key: sent.key }, ports: ports });
            is([mine, events], [["mine"], ["activated"]], "this page's");
        });
    },
    "a click on a notification finds its tab": function () {
        var on = {}, focused = [];
        var client = function (name, answers) {
            return { focus: function () { focused.push(name); }, postMessage: function (d, ports) {
                if (answers && d.page === "p2") ports[0].to.onmessage({}); } };
        };
        var list = [client("first", false), client("second", true)], opened = [];
        new Function("self", "MessageChannel", read("../lib/wui/web/notification-sw.js"))({
            addEventListener: function (t, fn) { on[t] = fn; }, skipWaiting: function () {},
            clients: { matchAll: function () { return Promise.resolve(list); }, openWindow: function (u) { opened.push(u); } }
        }, function () { this.port1 = {}; this.port2 = { to: this.port1 }; });
        var click = function (page) {
            return new Promise(function (done) {
                on.notificationclick({ notification: { data: { page: page }, close: function () {} }, waitUntil: function (p) { p.then(done); } });
            });
        };
        return click("p2").then(function () {
            is(focused, ["second"], "the one that showed it");
            return click("gone");
        }).then(function () {
            is(focused, ["second", "first"], "none answers");
            list = [];
            return click("p2");
        }).then(function () { is(opened, ["/"], "no tab left"); });
    }
};

// A web server in front does the login (plans/033-wui-web-app.md §5.4), and it has ended.
cases.loginInFront = function () {
    var redirect = { type: "opaqueredirect" }, plain = { type: "basic" };
    // [answer to /_qore/session, its body, fetch's answer, who does the login, what the page is then]
    var rounds = [
        [401, "", null, "proxy", "unauthorized"],
        [200, "<form>", null, "proxy", "unauthorized"],
        [403, "<form>", null, "proxy", "unauthorized"],
        [0, "", redirect, "proxy", "unauthorized"],
        [0, "", plain, "proxy", "closed"],
        [0, "", null, "proxy", "closed"],                                // down: fetch fails as well
        [502, "Bad Gateway", null, "proxy", "closed"],
        [200, '{"auth":"proxy","principal":"alice"}', null, "proxy", "closed"],
        [0, "", redirect, undefined, "closed"],                          // no login in front
        [200, "<form>", null, undefined, "closed"]
    ];
    return (function next() {
        var r = rounds.shift();
        if (!r) return;
        httpStatus = r[0];
        httpBody = r[1];
        var asked = "", app = page({ minDelay: 1000, boot: { login: r[3] }, fetch: function (url, how) {
            asked = url + " " + how.redirect;
            return r[2] ? Promise.resolve(r[2]) : Promise.reject(new TypeError("Failed to fetch"));
        } });
        last().die();
        return later(15).then(function () {
            is(app.status, r[4], JSON.stringify(r));
            is(asked, r[0] === 0 && r[3] ? "http://device/_qore/session manual" : "", "asked again: " + JSON.stringify(r));
            app.close();
            return next();
        });
    })();
};

var names = argv.length > 1 ? argv.slice(1) : Object.keys(cases), failed = 0;
(function next() {
    var name = names.shift();
    if (name === undefined) {
        print(failed ? failed + " failed" : "wui client ok");
        exit(failed ? 1 : 0);
        return;
    }
    httpStatus = 0;
    httpHeld = null;
    httpBody = "{}";
    var over = false, end = function (e) {
        if (over) return;
        over = true;
        if (e) { failed++; print("FAIL " + name + ": " + (e.message || e)); }
        apps.splice(0).forEach(function (a) { a.close(); });
        setTimeout(next, 0);
    };
    setTimeout(function () { end("timeout"); }, 5000);
    try { Promise.resolve(cases[name]()).then(function () { end(); }, function (e) { end(e || "rejected"); }); }
    catch (e) { end(e); }
})();
