// requires: httpserver
// Lets the browser checks, which are written for Chrome's DevTools protocol, run in Firefox:
// a server that takes the calls they make and passes them on as WebDriver BiDi, which is what
// Firefox speaks. Only those calls. Started by browser.sh:
//
//   qorejs firefox-cdp.js <ws://… of Firefox>      prints "page: ws://…" for the check
var Q = require('qore:httpserver');

var fx = new Q.WebSocket(), nextId = 1, waiting = {}, check = null, page = "", blocked = [];

function bidi(method, params) {
    return new Promise(function (resolve, reject) {
        var id = nextId++;
        waiting[id] = { resolve: resolve, reject: reject };
        fx.send(JSON.stringify({ id: id, method: method, params: params }));
    });
}
function tell(method, params, session) {
    if (check) check.send(JSON.stringify(Object.assign({ method: method, params: params }, session ? { sessionId: session } : {})));
}

// A value as BiDi writes it, as the plain one it stands for.
function plain(v) {
    if (v.type === "array") return v.value.map(plain);
    if (v.type === "object") return v.value.reduce(function (o, e) { o[e[0]] = plain(e[1]); return o; }, {});
    return v.type === "null" ? null : v.value;
}

var KEYS = { Enter: "\uE006", Tab: "\uE004", Escape: "\uE00C", Backspace: "\uE003", ArrowLeft: "\uE012" };
var MODIFIERS = { 1: "\uE00A", 2: "\uE009", 8: "\uE008" };
function act(source) { return bidi("input.performActions", { context: page, actions: [source] }); }

var CALLS = {
    "Runtime.evaluate": function (p, context) {
        return bidi("script.evaluate", { expression: p.expression, target: { context: context }, awaitPromise: true,
                                         resultOwnership: "none", userActivation: !!p.userGesture }).then(function (r) {
            if (r.type === "exception") return { exceptionDetails: { exception: { description: r.exceptionDetails.text } } };
            return { result: { value: plain(r.result) } };
        });
    },
    "Page.navigate": function (p) { return bidi("browsingContext.navigate", { context: page, url: p.url, wait: "none" }); },
    "Page.reload": function () { return bidi("browsingContext.reload", { context: page, wait: "none" }); },
    "Page.captureScreenshot": function () { return bidi("browsingContext.captureScreenshot", { context: page }); },
    "Page.addScriptToEvaluateOnNewDocument": function (p) {
        return bidi("script.addPreloadScript", { functionDeclaration: "() => {" + p.source + "}" });
    },
    "Emulation.setDeviceMetricsOverride": function (p) {
        return bidi("browsingContext.setViewport", { context: page, viewport: { width: p.width, height: p.height } });
    },
    "Emulation.setGeolocationOverride": function (p) { return bidi("emulation.setGeolocationOverride", { contexts: [page], coordinates: p }); },
    "Browser.grantPermissions": function (p) {
        return bidi("script.evaluate", { expression: "location.origin", target: { context: page }, awaitPromise: false }).then(function (r) {
            return Promise.all(p.permissions.map(function (name) {
                return bidi("permissions.setPermission", { descriptor: { name: name }, state: "granted", origin: r.result.value });
            }));
        });
    },
    "Network.setBlockedURLs": function (p) {
        blocked = p.urls.map(function (url) { return url.replace(/^\*/, ""); });
        return bidi("session.subscribe", { events: ["network.beforeRequestSent"] }).then(function () {
            return bidi("network.addIntercept", { phases: ["beforeRequestSent"] });
        });
    },
    "Input.dispatchKeyEvent": function (p) {
        var held = [1, 2, 8].filter(function (bit) { return p.modifiers & bit; }).map(function (bit) { return MODIFIERS[bit]; });
        var key = { type: p.type, value: KEYS[p.key] || p.key }, all = held.map(function (m) { return { type: p.type, value: m }; });
        return act({ type: "key", id: "keyboard", actions: p.type === "keyDown" ? all.concat(key) : [key].concat(all) });
    },
    "Input.dispatchMouseEvent": function (p) {
        var actions = [{ type: "pointerMove", x: Math.round(p.x), y: Math.round(p.y) }];
        if (p.type !== "mouseMoved") actions.push({ type: p.type === "mousePressed" ? "pointerDown" : "pointerUp", button: 0 });
        return act({ type: "pointer", id: "mouse", parameters: { pointerType: "mouse" }, actions: actions });
    },
    "Input.insertText": function (p, context) {
        return CALLS["Runtime.evaluate"]({ expression: "document.execCommand('insertText', false, " + JSON.stringify(p.text) + ")" }, context);
    }
};
// What Firefox does by itself, or by a setting browser.sh gives it.
["Page.enable", "Runtime.enable", "Log.enable", "Network.enable", "Target.setAutoAttach", "Emulation.setEmulatedMedia",
 "Emulation.setFocusEmulationEnabled"].forEach(function (name) { CALLS[name] = function () { return Promise.resolve({}); }; });

function event(name, p) {
    if (name === "log.entryAdded") {
        var session = p.source.context === page ? "" : p.source.context;
        if (p.type === "javascript") {
            if (p.level === "error") tell("Runtime.exceptionThrown", { exceptionDetails: { text: p.text } }, session);
        } else if (p.level === "error" || p.level === "warn")
            tell("Runtime.consoleAPICalled", { type: p.level === "warn" ? "warning" : "error", args: [{ value: p.text }] }, session);
    } else if (name === "browsingContext.contextCreated" && p.parent) {
        tell("Target.attachedToTarget", { sessionId: p.context });
    } else if (name === "browsingContext.contextDestroyed" && p.parent) {
        tell("Target.detachedFromTarget", { sessionId: p.context });
    } else if (name === "network.beforeRequestSent" && p.isBlocked) {
        var no = blocked.some(function (end) { return p.request.url.split("?")[0].slice(-end.length) === end; });
        bidi(no ? "network.failRequest" : "network.continueRequest", { request: p.request.request }).catch(function () {});
    }
}

fx.message.connect(function (text) {
    var m = JSON.parse(text), w = waiting[m.id];
    if (m.type === "event") return event(m.method, m.params);
    if (!w) return;
    delete waiting[m.id];
    if (m.type === "error") w.reject(new Error(m.error + ": " + m.message)); else w.resolve(m.result);
});
fx.closed.connect(function () { exit(0); });
fx.error.connect(function (e) { print("FAIL: Firefox: " + e); exit(1); });

var server = new Q.HttpServer();
server.ws('/page', function (ws) {
    check = ws;
    ws.closed.connect(function () { check = null; });
    ws.message.connect(function (text) {
        var m = JSON.parse(text), call = CALLS[m.method];
        function answer(more) { if (check) check.send(JSON.stringify(Object.assign({ id: m.id }, more))); }
        if (!call) return answer({ error: { message: m.method + ": not in firefox-cdp.js" } });
        call(m.params || {}, m.sessionId || page).then(function (result) { answer({ result: result || {} }); },
                                                       function (e) { answer({ error: { message: e.message } }); });
    });
});
fx.connected.connect(function () {
    bidi("session.new", { capabilities: {} })
    .then(function () { return bidi("browsingContext.getTree", {}); })
    .then(function (tree) {
        page = tree.contexts[0].context;
        return bidi("session.subscribe", { events: ["log.entryAdded", "browsingContext.contextCreated", "browsingContext.contextDestroyed"] });
    })
    .then(function () { print("page: ws://127.0.0.1:" + server.listen("127.0.0.1", 0) + "/page"); })
    .catch(function (e) { print("FAIL: " + e.message); exit(1); });
});
fx.open(argv[1] + "/session");
