// requires: httpserver
// The Wui browser patcher (lib/web/wui.js) driven INSIDE qorejs against a
// minimal fake DOM — plans/wui.md §11.4 tier 1. The patcher is the real file a
// browser loads from /_qore/wui.js; only `document` and `WebSocket` are
// stand-ins. Driven by test-wui-rung1.sh, which owns the --serve-web server.
//
//   qorejs wui-dom-check.js dom <host:port>       the patcher end to end
//   qorejs wui-dom-check.js hostile <host:port>   raw frames vs the §9.9b whitelist
//   qorejs wui-dom-check.js list <host:port>      the keyed Repeater (fixtures/wui-list.qml)
//   qorejs wui-dom-check.js todo <host:port>      TodoMVC (examples/wui/todo.qml), incl. the
//                                                 §6.5 acceptance test: an edit in progress
//                                                 survives other rows' toggle/remove
//   qorejs wui-dom-check.js render <host:port>    any document: print its title + text
//   qorejs wui-dom-check.js login <host:port> <cookie>
//          a credentialed host: no cookie -> probe -> "unauthorized"; with the
//          session cookie (minted by the runner with curl — it stands in for
//          the browser's jar) the document sees Page.principal.
//
// exit() is deferred (quirk #7) — every failure path returns after it.
var Q = require('qore:httpserver');
var Wui = require('../../lib/web/wui.js');

var mode = argv[1], bind = argv[2], cookieArg = argv[3] || "";
var WS_URL = "ws://" + bind + "/wui";

var failed = false;
function fail(msg) { if (failed) return; failed = true; print("FAIL " + msg); exit(1); }
function pass(msg) { print("PASS " + msg); }
var guard = setTimeout(function () { fail("timeout in mode " + mode); }, 30000);

// --- a fake DOM: just what wui.js touches ------------------------------------
function Text(data) { this.nodeType = 3; this.data = data; this.parentNode = null; }
function Elem(tag) {
    this.nodeType = 1;
    this.tagName = tag.toUpperCase();
    this.childNodes = [];
    this.parentNode = null;
    this.attributes = {};
    this.style = {};
    this.className = "";
    this.listeners = {};
}
Object.defineProperty(Elem.prototype, "firstChild", {
    get: function () { return this.childNodes[0] || null; }
});
Elem.prototype.insertBefore = function (n, ref) {
    if (n.parentNode) n.parentNode.removeChild(n);
    var i = ref ? this.childNodes.indexOf(ref) : -1;
    if (i < 0) this.childNodes.push(n); else this.childNodes.splice(i, 0, n);
    n.parentNode = this;
    return n;
};
Elem.prototype.appendChild = function (n) { return this.insertBefore(n, null); };
Elem.prototype.removeChild = function (n) {
    var i = this.childNodes.indexOf(n);
    if (i >= 0) this.childNodes.splice(i, 1);
    n.parentNode = null;
    return n;
};
Elem.prototype.setAttribute = function (k, v) { this.attributes[k] = String(v); };
Elem.prototype.removeAttribute = function (k) {
    delete this.attributes[k];
    if (k === "style") this.style = {};
};
Elem.prototype.getAttribute = function (k) { return k in this.attributes ? this.attributes[k] : null; };
Elem.prototype.addEventListener = function (type, fn) {
    (this.listeners[type] || (this.listeners[type] = [])).push(fn);
};
Elem.prototype.dispatch = function (type, init) {
    var e = { type: type, defaultPrevented: false,
              preventDefault: function () { this.defaultPrevented = true; } };
    for (var k in (init || {})) e[k] = init[k];
    (this.listeners[type] || []).slice().forEach(function (fn) { fn(e); });
    return e;
};
// Focus, as far as wui.js can observe it: one focused element per process
// (each mode drives one document), blur/focus events on the change.
var focusedEl = null;
Elem.prototype.focus = function () {
    if (focusedEl === this) return;
    var prev = focusedEl;
    focusedEl = this;
    if (prev) prev.dispatch("blur");
    this.dispatch("focus");
};
Elem.prototype.text = function () {
    return this.childNodes.map(function (c) { return c.nodeType === 3 ? c.data : c.text(); }).join("");
};
function FakeDocument() {
    this.title = "";
    this.head = new Elem("head");
    this.body = new Elem("body");
    this.root = new Elem("div");
    this.body.appendChild(this.root);
}
FakeDocument.prototype.createElement = function (t) { return new Elem(t); };
FakeDocument.prototype.createTextNode = function (d) { return new Text(d); };
FakeDocument.prototype.getElementById = function () { return this.root; };

function hasClass(el, c) { return (" " + el.className + " ").indexOf(" " + c + " ") >= 0; }
function all(el, pred, out) {
    out = out || [];
    if (el.nodeType !== 1) return out;
    if (pred(el)) out.push(el);
    el.childNodes.forEach(function (c) { all(c, pred, out); });
    return out;
}
function byClass(el, c) { return all(el, function (e) { return hasClass(e, c); }); }
function kids(el) { return el.childNodes.filter(function (c) { return c.nodeType === 1; }); }

function byKey(el, k) {
    if (el.nodeType !== 1) return null;
    if (el.attributes["data-k"] === k) return el;
    for (var i = 0; i < el.childNodes.length; i++) {
        var r = byKey(el.childNodes[i], k);
        if (r) return r;
    }
    return null;
}

// --- browser WebSocket API over qore's ----------------------------------------
var shimOrigin = "", shimCookie = "";
function BrowserWS(url) {
    var self = this, ws = new Q.WebSocket(), done = false;
    this.readyState = 0;
    function closeOnce(code, reason) {
        if (done) return;
        done = true;
        self.readyState = 3;
        if (self.onclose) self.onclose({ code: code, reason: reason || "" });
    }
    ws.connected.connect(function () { self.readyState = 1; if (self.onopen) self.onopen({}); });
    ws.message.connect(function (t) { if (self.onmessage) self.onmessage({ data: t }); });
    ws.closed.connect(function (code, reason) { closeOnce(code, reason); });
    ws.error.connect(function (e) {
        if (self.onerror) self.onerror({ message: e });
        if (self.readyState !== 1) closeOnce(1006, String(e));
    });
    this.send = function (t) { ws.send(t); };
    this.close = function (c, r) { if (!done) ws.close(c || 1000, r || ""); };
    var headers = {};
    if (shimOrigin) headers["Origin"] = shimOrigin;
    if (shimCookie) headers["Cookie"] = shimCookie;
    ws.open(url, { headers: headers });
}

// Poll until pred() is truthy (or fail after `ms`).
function until(what, pred, ms) {
    return new Promise(function (resolve, reject) {
        var t0 = Date.now();
        (function tick() {
            var v;
            try { v = pred(); } catch (e) { v = false; }
            if (v) return resolve(v);
            if (Date.now() - t0 > (ms || 3000)) return reject(new Error("never: " + what));
            setTimeout(tick, 10);
        })();
    });
}
function sleep(ms) { return new Promise(function (r) { setTimeout(r, ms); }); }

// -----------------------------------------------------------------------------
if (mode === "dom") {
    var doc = new FakeDocument();
    var app = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: doc, root: doc.root,
                            debounce: 40, minDelay: 100, maxDelay: 200 });
    var k = function (key) { return byKey(doc.root, key); };
    var title = function () { return k("title").text(); };
    var sent = 0;
    // Count outbound frames: the provenance check below needs "no echo" to be
    // an observation, not an absence of evidence.
    var origSend = app._send;
    app._send = function (f) { sent++; return origSend.call(this, f); };

    until("ready", function () { return app.status === "open"; }).then(function () {
        // --- the first dump -------------------------------------------------
        if (doc.title !== "fixture") throw new Error("document.title " + doc.title);
        if (doc.head.childNodes.length !== 1 || doc.head.childNodes[0].attributes.href !== "app.css")
            throw new Error("stylesheet link");
        if (title() !== "clicks=0 draft=seed") throw new Error("h1 " + title());
        if (k("draft").value !== "seed") throw new Error("input value " + k("draft").value);
        if (k("flag").type !== "checkbox") throw new Error("enum type -> " + k("flag").type);
        if (k("shown").style.display !== "none") throw new Error("visible:false not display:none");
        if (k("shown").className !== "note big") throw new Error("classes " + k("shown").className);
        if (k("entered").style.color !== "red") throw new Error("css map");
        if (k("locked").disabled !== true) throw new Error("disabled prop");
        if (k("inert").listeners.click) throw new Error("a listener on a button with no handler");
        if (!k("inc").listeners.click) throw new Error("no listener on the handled button");
        if (k("box").childNodes.length !== 2) throw new Error("box children");
        pass("first dump: tree, text, attrs, props, enum, css, classes, visible, listeners");

        // --- an event round trip ------------------------------------------
        var e = k("inc").dispatch("click");
        if (!e.defaultPrevented) throw new Error("handled click not preventDefault'ed");
        return until("click reached the page", function () { return title() === "clicks=1 draft=seed"; });
    }).then(function () {
        pass("click -> server state -> DOM");

        // --- typing: debounced write-back, no echo ------------------------
        var inp = k("draft");
        inp.value = "hel"; inp.dispatch("input");
        inp.value = "hello"; inp.dispatch("input");
        sent = 0;
        return until("debounced write", function () { return title() === "clicks=1 draft=hello"; });
    }).then(function () {
        if (sent !== 1) throw new Error("two keystrokes sent " + sent + " frames (debounce)");
        if (k("draft").value !== "hello") throw new Error("echo clobbered the input");
        pass("typing: one debounced set, page state follows, no echo");

        // --- Enter: the payload carries the value, the server clears it ----
        var inp = k("draft");
        inp.value = "submitted text";
        inp.dispatch("input");                       // pending, not yet flushed
        var e = inp.dispatch("keydown", { key: "Enter" });
        if (!e.defaultPrevented) throw new Error("handled Enter not preventDefault'ed");
        return until("server cleared the input", function () {
            return k("entered").text() === "submitted text" && inp.value === "";
        });
    }).then(function () {
        var n = app.nodes[Object.keys(app.nodes).filter(function (id) {
            return app.nodes[id].el === k("draft"); })[0]];
        if (!(n.epoch.value >= 1)) throw new Error("server write carried no epoch");
        pass("Enter: value in the payload, deliberate server write wins (epoch " + n.epoch.value + ")");

        // --- a keydown that is not Enter is not relayed --------------------
        sent = 0;
        k("draft").dispatch("keydown", { key: "a" });
        if (sent !== 0) throw new Error("a non-Enter key was relayed");

        // --- checkbox: immediate write, visibility follows -----------------
        var cb = k("flag");
        cb.checked = true;
        cb.dispatch("input");                        // browsers fire both; value must not go up
        cb.dispatch("change");
        return until("flag on", function () { return k("shown").style.display === ""; });
    }).then(function () {
        pass("checkbox -> checked written -> visible:true restores display");

        // --- a disabled control: the patcher relays nothing it has no handler
        // for, and the server drops a click on a disabled node (rule 3) ------
        var before = title();
        k("locked").dispatch("click");
        return sleep(150).then(function () {
            if (title() !== before) throw new Error("a disabled button's handler ran");
        });
    }).then(function () {
        pass("disabled control: click dropped server-side");

        // --- a node the server destroys --------------------------------------
        k("kill").dispatch("click");
        return until("victim removed", function () {
            return !k("victim") && k("box").childNodes.length === 1 && k("box").text() === "survivor";
        });
    }).then(function () {
        pass("server-side destroy -> rm");
        if (k("who").text() !== "principal=") throw new Error("principal " + k("who").text());

        // --- isolation: a second connection is a separate instance ---------
        var doc2 = new FakeDocument();
        var app2 = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: doc2, root: doc2.root });
        return until("second app", function () { return app2.status === "open"; }).then(function () {
            var t2 = byKey(doc2.root, "title").text();
            if (t2 !== "clicks=0 draft=seed") throw new Error("second session saw " + t2);
            if (!byKey(doc2.root, "victim")) throw new Error("second session lost the victim");
            app2.close();
            pass("per-connection instance: the second tab starts fresh");
        });
    }).then(function () {
        clearTimeout(guard);
        print("DOM OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

// -----------------------------------------------------------------------------
} else if (mode === "hostile") {
    // A raw client — no patcher, no good manners (the rung5-acl.js pattern).
    var ws = new Q.WebSocket();
    var frames = [], closedCode = -1;
    ws.message.connect(function (t) { frames.push(JSON.parse(t)); });
    ws.closed.connect(function (code) { closedCode = code; });
    function id(key) {
        var f = frames.filter(function (x) {
            return x.t === "ins" && x.props && x.props.attrs && x.props.attrs["data-k"] === key; })[0];
        return f ? f.id : -1;
    }
    function textOf(key) {
        var i = id(key), v = null;
        frames.forEach(function (f) {
            if (f.t === "ins" && f.id === i) v = f.props.text;
            if (f.t === "prop" && f.id === i && f.name === "text") v = f.value;
        });
        return v;
    }
    function raw(o) { ws.send(JSON.stringify(o)); }
    ws.open(WS_URL, {});

    until("dump", function () { return frames.some(function (f) { return f.t === "ready"; }); }).then(function () {
        raw({ t: "ev", id: id("inert"), name: "clicked", args: [] });              // rule 2
        raw({ t: "ev", id: 9999, name: "clicked", args: [] });                      // rule 1
        raw({ t: "set", id: id("title"), name: "text", value: "pwned" });           // rule 4
        raw({ t: "set", id: id("draft"), name: "value", value: 42, epoch: 0 });     // rule 5 type
        raw({ t: "ev", id: id("inc"), name: "clicked", args: ["extra"] });          // rule 5 arity
        raw({ t: "ev", id: id("inc"), name: "nope", args: [] });                    // not an event
        raw({ t: "ev", id: id("locked"), name: "clicked", args: [] });              // rule 3 (silent)
        raw({ t: "ev", id: id("inc"), name: "clicked", args: [] });                 // the one good frame
        return until("the good click", function () { return textOf("title") === "clicks=1 draft=seed"; });
    }).then(function () {
        if (textOf("title").indexOf("pwned") >= 0) throw new Error("server-owned text was written");
        pass("whitelist: forged/unknown/off-schema frames refused, the valid one applied");

        // Stale epoch: the server makes a deliberate write (epoch 1); a client
        // edit tagged with the older epoch must lose.
        raw({ t: "ev", id: id("draft"), name: "enterPressed", args: ["x"] });       // server clears draft
        return until("server write", function () {
            return frames.some(function (f) { return f.t === "prop" && f.id === id("draft") && f.epoch === 1; });
        });
    }).then(function () {
        raw({ t: "set", id: id("draft"), name: "value", value: "stale", epoch: 0 });
        raw({ t: "set", id: id("draft"), name: "value", value: "fresh", epoch: 1 });
        return until("fresh applied", function () { return textOf("title") === "clicks=1 draft=fresh"; });
    }).then(function () {
        pass("stale-epoch write dropped, current-epoch write applied");

        // Rule 6: enough violations close the connection (policy violation).
        for (var i = 0; i < 25; i++) raw({ t: "ev", id: 424242, name: "clicked", args: [] });
        return until("closed by policy", function () { return closedCode >= 0; });
    }).then(function () {
        if (closedCode !== 1008) throw new Error("close code " + closedCode);
        pass("repeated violations close the connection (1008)");
        clearTimeout(guard);
        print("HOSTILE OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "list") {
    // The keyed Repeater on the wire: which frames each kind of update costs,
    // and that the browser's DOM nodes — with an edit in progress — survive.
    var docK = new FakeDocument();
    var appK = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docK, root: docK.root,
                             debounce: 40 });
    var kk = function (key) { return byKey(docK.root, key); };
    var frames = [];
    var origFrame = appK._frame;
    appK._frame = function (f) { frames.push(f); return origFrame.call(this, f); };
    var types = function () {
        var c = {};
        frames.forEach(function (f) { c[f.t] = (c[f.t] || 0) + 1; });
        return c;
    };
    var order = function () {
        return kids(kk("list")).map(function (e) { return e.attributes["data-k"]; }).join(",");
    };
    var edit2, label3;
    var survived = function (where) {
        if (kk("edit2") !== edit2) throw new Error(where + ": the edited row's input was recreated");
        if (edit2.value !== "half-typed") throw new Error(where + ": edit value " + edit2.value);
        if (focusedEl !== edit2) throw new Error(where + ": focus lost");
    };

    until("open", function () { return appK.status === "open"; }).then(function () {
        if (order() !== "head,row1,row2,row3,row4,tail") throw new Error("order " + order());
        if (kk("label2").text() !== "1:two") throw new Error("label2 " + kk("label2").text());
        pass("first dump: delegates in the Repeater's slot, between static siblings");

        edit2 = kk("edit2");
        kk("label2").dispatch("dblclick");
        return until("focus frame", function () { return focusedEl === edit2; });
    }).then(function () {
        pass("Element.focus() -> focus frame -> the browser focuses the row's input");

        edit2.value = "half-typed";
        edit2.dispatch("input");                     // still pending (debounced)
        frames = [];
        kk("toggle1").dispatch("click");
        return until("row1 done", function () { return hasClass(kk("row1"), "done"); });
    }).then(function () {
        var c = types();
        if (c.ins || c.rm || c.mv) throw new Error("a toggle touched the node set: " + JSON.stringify(c));
        if (c.prop !== 1) throw new Error("a toggle cost " + c.prop + " prop frames, want 1");
        survived("toggle");
        pass("toggle another row: ONE prop frame; the edit in progress survives (node, value, focus)");

        frames = [];
        label3 = Object.keys(appK.nodes).filter(function (id) {
            return appK.nodes[id].el === kk("label3"); })[0];
        kk("remove3").dispatch("click");
        return until("row3 gone", function () { return !kk("row3"); });
    }).then(function () {
        // A removed row's node id is dead server-side (rule 1) — the runner
        // greps the refusal.
        appK._ws.send(JSON.stringify({ t: "ev", id: Number(label3), name: "doubleClicked", args: [] }));
        var c = types();
        if (c.rm !== 1 || c.ins || c.mv) throw new Error("remove cost " + JSON.stringify(c));
        if (order() !== "head,row1,row2,row4,tail") throw new Error("order " + order());
        if (kk("label4").text() !== "2:four") throw new Error("index not updated: " + kk("label4").text());
        survived("remove");
        pass("remove another row: one rm, later indices update, the edit survives");

        frames = [];
        kk("reverse").dispatch("click");
        return until("reversed", function () { return order() === "head,row4,row2,row1,tail"; });
    }).then(function () {
        var c = types();
        if (c.ins || c.rm || !c.mv) throw new Error("reverse cost " + JSON.stringify(c));
        if (kk("label4").text() !== "0:four" || kk("label1").text() !== "2:one")
            throw new Error("indices after reverse");
        survived("reverse");
        pass("reorder: " + c.mv + " mv, no ins/rm — DOM nodes move, the edit survives");

        edit2.dispatch("keydown", { key: "Enter" });
        return until("commit", function () { return kk("committed").text() === "2=half-typed"; });
    }).then(function () {
        pass("the edit commits from its row afterwards");

        frames = [];
        kk("add").dispatch("click");
        return until("row5", function () { return kk("row5"); });
    }).then(function () {
        var c = types();
        if (c.rm || c.mv || c.ins !== 3) throw new Error("append cost " + JSON.stringify(c));
        if (order() !== "head,row4,row2,row1,row5,tail") throw new Error("order " + order());
        pass("append: one row (3 nodes) inserted before the static tail");

        kk("dup").dispatch("click");
        return until("dup", function () { return kk("label2") && kk("label2").text() === "3:dup"; });
    }).then(function () {
        if (order() !== "head,row4,row1,row5,row2,tail") throw new Error("order " + order());
        if (kk("edit2") !== edit2) throw new Error("a duplicate key recreated the row");
        pass("duplicate key: the last row wins, the delegate is kept");

        kk("more").dispatch("click");
        return until("n=3", function () { return kk("count").text() === "n0n1n2"; });
    }).then(function () {
        pass("count model");
        if (kk("words").text() !== "0=alpha1=beta") throw new Error("words " + kk("words").text());
        kk("push").dispatch("click");
        return until("gamma", function () { return kk("words").text() === "0=alpha1=beta2=gamma"; });
    }).then(function () {
        pass("unkeyed list + a delegate with required modelData/index");
        clearTimeout(guard);
        print("LIST OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "todo") {
    // TodoMVC (examples/wui/todo.qml) through its own class names — the §6.5
    // acceptance test is the editing row surviving the other rows' updates.
    var docT = new FakeDocument();
    var appT = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docT, root: docT.root,
                             debounce: 40 });
    var q = function (c) { return byClass(docT.root, c)[0]; };
    var rows = function () { return kids(q("todo-list")); };
    var labelOf = function (li) {
        return all(li, function (e) { return e.tagName === "LABEL"; })[0];
    };
    var titles = function () { return rows().map(function (li) { return labelOf(li).text(); }).join("|"); };
    var countText = function () { return q("todo-count").text(); };
    var enter = function (input, text) {
        input.value = text;
        input.dispatch("input");
        return input.dispatch("keydown", { key: "Enter" });
    };
    var add = function (text) {
        var n = rows().length;
        enter(q("new-todo"), text);
        return until("added " + text, function () { return rows().length === n + 1; });
    };
    var walk, walkEdit;
    var stillEditing = function (where) {
        if (rows().indexOf(walk) < 0) throw new Error(where + ": the editing row was recreated");
        if (!hasClass(walk, "editing")) throw new Error(where + ": left editing mode");
        if (byClass(walk, "edit")[0] !== walkEdit) throw new Error(where + ": edit input recreated");
        if (walkEdit.value !== "walk the dog") throw new Error(where + ": edit value " + walkEdit.value);
        if (focusedEl !== walkEdit) throw new Error(where + ": focus lost");
    };

    until("open", function () { return appT.status === "open"; }).then(function () {
        if (docT.title !== "Wui • TodoMVC") throw new Error("title " + docT.title);
        if (focusedEl !== q("new-todo")) throw new Error("new-todo not focused at start");
        if (q("main").style.display !== "none" || q("footer").style.display !== "none")
            throw new Error("main/footer shown with no todos");
        pass("start: empty list, main + footer hidden, the new-todo input focused");
        return add("buy milk");
    }).then(function () { return add("walk dog"); })
      .then(function () { return add("write tests"); })
      .then(function () {
        if (titles() !== "buy milk|walk dog|write tests") throw new Error("titles " + titles());
        if (q("new-todo").value !== "") throw new Error("new-todo not cleared");
        if (countText() !== "3 items left") throw new Error("count " + countText());
        pass("add three: Enter carries the text, the server clears the input");

        walk = rows()[1];
        walkEdit = byClass(walk, "edit")[0];
        labelOf(walk).dispatch("dblclick");
        return until("editing", function () {
            return hasClass(walk, "editing") && focusedEl === walkEdit && walkEdit.value === "walk dog";
        });
    }).then(function () {
        pass("double-click: the row enters editing, its input is filled and focused");
        walkEdit.value = "walk the dog";
        walkEdit.dispatch("input");

        var t = byClass(rows()[0], "toggle")[0];
        t.checked = true;
        t.dispatch("change");
        return until("first done", function () { return hasClass(rows()[0], "completed"); });
    }).then(function () {
        stillEditing("toggle");
        if (countText() !== "2 items left") throw new Error("count " + countText());
        pass("ACCEPTANCE: another row toggled — the edit in progress survives");

        byClass(rows()[2], "destroy")[0].dispatch("click");
        return until("third removed", function () { return rows().length === 2; });
    }).then(function () {
        stillEditing("remove");
        pass("ACCEPTANCE: another row removed — the edit in progress survives");

        walkEdit.dispatch("keydown", { key: "Enter" });
        return until("renamed", function () {
            return titles() === "buy milk|walk the dog" && !hasClass(walk, "editing");
        });
    }).then(function () {
        pass("Enter commits the edit");

        labelOf(walk).dispatch("dblclick");
        return until("editing again", function () { return hasClass(walk, "editing"); });
    }).then(function () {
        walkEdit.value = "zzz";
        walkEdit.dispatch("input");
        walkEdit.dispatch("keydown", { key: "Escape" });
        return until("cancelled", function () { return !hasClass(walk, "editing"); });
    }).then(function () {
        if (titles() !== "buy milk|walk the dog") throw new Error("Escape kept the edit: " + titles());
        pass("Escape discards the edit");

        labelOf(walk).dispatch("dblclick");
        return until("editing a third time", function () {
            return hasClass(walk, "editing") && walkEdit.value === "walk the dog";
        });
    }).then(function () {
        walkEdit.value = "walk the cat";
        walkEdit.dispatch("input");
        q("new-todo").focus();                       // blur the edit
        return until("blur commit", function () { return titles() === "buy milk|walk the cat"; });
    }).then(function () {
        pass("blur commits (the pending input is flushed before the event)");

        var links = all(q("filters"), function (e) { return e.tagName === "A"; });
        var e = links[1].dispatch("click");
        if (!e.defaultPrevented) throw new Error("a handled link click navigated");
        return until("active filter", function () {
            return titles() === "walk the cat" && hasClass(links[1], "selected") && !hasClass(links[0], "selected");
        }).then(function () {
            links[2].dispatch("click");
            return until("completed filter", function () { return titles() === "buy milk"; });
        }).then(function () {
            links[0].dispatch("click");
            return until("all filter", function () { return titles() === "buy milk|walk the cat"; });
        });
    }).then(function () {
        pass("filters: Active / Completed / All");

        q("clear-completed").dispatch("click");
        return until("cleared", function () {
            return titles() === "walk the cat" && q("clear-completed").style.display === "none";
        });
    }).then(function () {
        pass("Clear completed");

        add("one more");
        return until("two rows", function () { return rows().length === 2; });
    }).then(function () {
        var all_ = q("toggle-all");
        all_.checked = true;
        all_.dispatch("change");
        return until("all done", function () {
            return rows().every(function (li) { return hasClass(li, "completed"); }) &&
                   countText() === "0 items left";
        });
    }).then(function () {
        pass("toggle-all");

        walk = rows()[0];
        walkEdit = byClass(walk, "edit")[0];
        labelOf(walk).dispatch("dblclick");
        return until("editing to empty", function () { return hasClass(walk, "editing"); });
    }).then(function () {
        enter(walkEdit, "   ");
        return until("emptied", function () { return titles() === "one more"; });
    }).then(function () {
        pass("an edit to blank removes the todo");
        clearTimeout(guard);
        print("TODO OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "render") {
    // Any document: connect, wait for the first dump, print the page's text.
    var docR = new FakeDocument();
    var appR = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docR, root: docR.root });
    until("open", function () { return appR.status === "open"; }).then(function () {
        clearTimeout(guard);
        print("TITLE " + docR.title);
        print("TEXT " + docR.root.text());
        print("RENDER OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else if (mode === "login") {
    shimOrigin = "http://" + bind;
    var docL = new FakeDocument();
    var appL = Wui.connect({ url: WS_URL, WebSocket: BrowserWS, document: docL, root: docL.root,
                             minDelay: 100, maxDelay: 200 });
    until("unauthorized", function () { return appL.status === "unauthorized"; }).then(function () {
        if (byKey(docL.root, "who")) throw new Error("rendered without a session");
        pass("no cookie: refused upgrade -> probe -> unauthorized, nothing rendered");
        shimCookie = cookieArg;
        appL.open();
        return until("open", function () { return appL.status === "open"; });
    }).then(function () {
        var who = byKey(docL.root, "who").text();
        if (who !== "principal=ops") throw new Error("who: " + who);
        pass("session cookie -> Page.principal = ops");
        clearTimeout(guard);
        print("LOGIN OK");
        exit(0);
    }).catch(function (e) { fail(String(e && e.message || e)); });

} else {
    print("usage: wui-dom-check.js dom|hostile|list|todo|render|login <host:port> [cookie]");
    exit(2);
}
