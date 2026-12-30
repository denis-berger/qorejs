// requires: httpserver
// The demo page (site/, plans/034-wui-github-pages.md) in a real Chrome: every example
// comes up and reacts, routes work, a broken document is reported, nothing goes to the
// console, two users see each other's changes. The examples are in sandboxed iframes, which
// are DevTools targets of their own: this attaches to them as they come.
//
//   qorejs wasm-site-check.js <page-ws-url> <http://host:port/>
//
// SHOTS=<dir>: a screenshot of every step. WIDTH, HEIGHT, DARK=1: how the page is shown.
var Q = require('qore:httpserver');

var wsUrl = argv[1], site = argv[2], shots = Sys.getenv("SHOTS");
var link = "";
var ws = new Q.WebSocket(), nextId = 1, waiting = {}, panes = [], users = {}, problems = [], failed = 0, done = false;

function finish(code) { if (done) return; done = true; exit(code); }
function say(ok, what, more) {
    if (!ok) failed++;
    print((ok ? "ok: " : "FAIL: ") + what + (ok || more === undefined ? "" : " (" + more + ")"));
}

// --- DevTools: `session` is "" for the page, else that of an iframe -------------------
// Where a step looks: "page", "pane" for the one iframe, or a user (after findUsers()).
function sessionOf(where) {
    return where === "page" ? "" : where === "pane" ? panes[panes.length - 1] : users[where];
}
function call(session, method, params) {
    return new Promise(function (resolve, reject) {
        var id = nextId++, m = { id: id, method: method, params: params || {} };
        if (session) m.sessionId = session;
        waiting[id] = { resolve: resolve, reject: reject, session: session };
        ws.send(JSON.stringify(m));
        setTimeout(function () { reject(new Error("no answer to " + method + " in 8 s")); }, 8000);
    });
}
// `gesture`: as if the user had done it. Not to look at something: it would allow the page what
// a browser refuses before the first click, such as the focus in TodoMVC.
function evaluate(session, expr, gesture) {
    return call(session, "Runtime.evaluate", { expression: expr, returnByValue: true, userGesture: !!gesture, awaitPromise: true })
        .then(function (r) {
            if (r.exceptionDetails) throw new Error(expr + ": " + JSON.stringify(r.exceptionDetails.exception.description));
            return r.result.value;
        });
}
function sleep(ms) { return new Promise(function (r) { setTimeout(r, ms); }); }
// Until `expr` is `want` (or true) there; the pane is asked anew each time, since it
// changes with the example.
function until(where, expr, want, what) {
    var t0 = Date.now(), last;
    if (want === undefined) want = true;
    return (function poll() {
        var session = sessionOf(where);
        return Promise.resolve(session === undefined ? undefined : evaluate(session, expr).catch(function (e) { return "threw " + e.message; }))
        .then(function (value) {
            last = value;
            if (value === want) return say(true, what);
            if (Date.now() - t0 > 6000) return say(false, what, "got " + JSON.stringify(last) + ", want " + JSON.stringify(want));
            return sleep(30).then(poll);
        });
    })();
}
function act(where, expr) {
    return evaluate(sessionOf(where), expr, true).catch(function (e) { say(false, "act", e.message); });
}
// Two iframes come in any order, and each says whose it is once it has something to show.
function findUsers(selector) {
    var t0 = Date.now();
    return (function look() {
        users = {};
        return Promise.all(panes.map(function (session) {
            return evaluate(session, textOf(selector)).then(function (user) { users[user] = session; });
        })).catch(function (e) {
            if (Date.now() - t0 > 6000) return say(false, "who is who", e.message);
            return sleep(30).then(look);
        });
    })();
}
function shot(name) {
    if (!shots) return Promise.resolve();
    return sleep(300).then(function () { return call("", "Page.captureScreenshot", { format: "png" }); }).then(function (r) {
        var f = new QFile(shots + "/" + name + ".png");
        if (f.open(QIODevice.WriteOnly)) { f.write(Bytes.fromBase64(r.data)); f.close(); }
    });
}

ws.message.connect(function (text) {
    var m = JSON.parse(text), p = m.params;
    if (m.id) {
        var w = waiting[m.id];
        delete waiting[m.id];
        if (!w) return;
        if (m.error) w.reject(new Error(m.error.message)); else w.resolve(m.result);
    } else if (m.method === "Target.attachedToTarget") {
        panes.push(p.sessionId);
        listen(p.sessionId);
    } else if (m.method === "Target.detachedFromTarget") {
        panes = panes.filter(function (session) { return session !== p.sessionId; });
        Object.keys(waiting).forEach(function (id) {        // Chrome does not answer these any more
            if (waiting[id].session !== p.sessionId) return;
            waiting[id].reject(new Error("the iframe is gone"));
            delete waiting[id];
        });
    } else if (m.method === "Runtime.consoleAPICalled" && (p.type === "error" || p.type === "warning")) {
        problems.push(p.args.map(function (a) { return a.value !== undefined ? String(a.value) : a.description; }).join(" "));
    } else if (m.method === "Runtime.exceptionThrown") {
        problems.push(p.exceptionDetails.exception ? p.exceptionDetails.exception.description : p.exceptionDetails.text);
    } else if (m.method === "Log.entryAdded" && p.entry.level === "error") {
        // Chrome's word for what the field log's steps below want to see refused.
        if (/^Permissions policy violation: Geolocation/.test(p.entry.text)) return;
        problems.push(p.entry.text + " " + (p.entry.url || ""));
    }
});
function listen(session) {
    var quiet = function () {};                 // the iframe may be gone already
    call(session, "Runtime.enable").catch(quiet);
    call(session, "Log.enable").catch(quiet);
}
function clean(what) {
    say(problems.length === 0, what + ": nothing on the console", problems.slice(0, 5).join(" | "));
    problems = [];
}

// --- what a visitor does --------------------------------------------------------------
var STATE = "document.documentElement.dataset.state";
var ADDRESS = "document.querySelector('.address').textContent";
function choose(name) { return act("page", "document.querySelector('#examples a[href=\"#" + name + "\"]').click()"); }
function count(selector) { return "document.querySelectorAll('" + selector + "').length"; }
function textOf(selector) { return "document.querySelector('" + selector + "').textContent"; }
function click(selector) { return act("pane", "document.querySelector('" + selector + "').click()"); }
function button(label, where) {
    return act(where || "pane", "[...document.querySelectorAll('button')].find(b => b.textContent === '" + label + "').click()");
}
// A click of the mouse, for what a browser allows only then: in the one iframe, or in that of
// a user, which is the `n`th on the page.
function press(element, user, n) {
    var box = "(e => { e.scrollIntoView({ block: 'center' }); const r = e.getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2]; })";
    var at;
    return evaluate(sessionOf(user || "pane"), box + "(" + element + ")").then(function (inner) {
        at = inner;
        return evaluate("", "(() => { const f = document.querySelectorAll('iframe')[" + (n || 0) + "]; f.scrollIntoView({ block: 'center' }); const r = f.getBoundingClientRect(); return [r.x, r.y]; })()");
    }).then(function (outer) {
        // Chrome learns where a scrolled iframe is with the next frames it draws.
        return sleep(300).then(function () { return outer; });
    }).then(function (outer) {
        at = { x: at[0] + outer[0], y: at[1] + outer[1], button: "left", clickCount: 1 };
        return call("", "Input.dispatchMouseEvent", Object.assign({ type: "mousePressed" }, at));
    }).then(function () { return call("", "Input.dispatchMouseEvent", Object.assign({ type: "mouseReleased" }, at)); })
    .catch(function (e) { say(false, "press", e.message); });
}
// The Traffic view: its first line, and what the messages say, in the first pane.
var TRAFFIC = "document.querySelector('.traffic > summary').textContent";
function messages(user) {
    return "[...document.querySelectorAll('.traffic')[" + (user === "ben" ? 1 : 0) + "].querySelectorAll('.messages summary')]" +
        ".map(s => s.children[0].textContent + ' ' + s.children[2].textContent)";
}
function pressPage(id) { return act("page", "document.getElementById('" + id + "').click()"); }
function replace(what, by) {
    return act("page", "(() => { const t = document.getElementById('text'); t.value = t.value.replace(" + what + ", " + JSON.stringify(by) + ");" +
        "t.dispatchEvent(new Event('input')); })()");
}
// The colours are a second layer behind the source: the same text, moved with it, and nothing that
// makes a letter wider or a line higher in one of them.
var LAYERS = "(() => { const t = document.getElementById('text'), c = document.getElementById('colors'), a = t.getBoundingClientRect(), b = c.getBoundingClientRect();" +
    "const differ = ['fontFamily', 'fontSize', 'fontWeight', 'lineHeight', 'letterSpacing', 'tabSize', 'whiteSpace', 'paddingLeft', 'paddingTop', 'borderLeftWidth', 'borderTopWidth']" +
    ".filter(p => [c, ...c.children].some(e => (e === c || !/^(padding|border)/.test(p)) && getComputedStyle(e)[p] !== getComputedStyle(t)[p]));" +
    "return !c.children.length ? 'no colours' : c.textContent !== t.value ? 'another text' : differ.length ? differ.join() :" +
    "Math.abs(a.x - t.scrollLeft - b.x) > .5 || Math.abs(a.y - t.scrollTop - b.y) > .5 ? 'another place' : 'same'; })()";
function kinds(text, file) {
    return "highlight(" + JSON.stringify(text) + ", '" + file + "').filter(p => p[0]).map(p => p.join(' ')).join('|')";
}
function reload(hash) {
    return call("", "Page.navigate", { url: site + "?" + nextId + hash });
}
var USERS = "[...document.querySelectorAll('.cliweb-main tbody tr td:first-child')].map(t => t.textContent).join()";     // or what else is in the table
var REAL_POSITION = "new Promise(r => Object.getOwnPropertyDescriptor(Navigator.prototype, 'geolocation').get.call(navigator)" +
    ".getCurrentPosition(() => r('found'), e => r(e.code), { timeout: 3000 }))";
var ERROR = "document.getElementById('error').textContent", STATUS = "document.getElementById('status').textContent";
var OUTPUT = "document.getElementById('output').textContent";
function type(selector, text) {
    return act("pane", "(() => { const i = document.querySelector('" + selector + "'); i.focus(); i.value = '" + text + "';" +
        "i.dispatchEvent(new Event('input', { bubbles: true }));" +
        "i.dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter', bubbles: true })); })()");
}

// The text of a terminal in the pane, the first or the second one.
function screen(n) { return "[...document.querySelectorAll('.qore-view')[" + (n || 0) + "].querySelectorAll('.qore-row')].map(r => r.textContent.trimEnd()).join('\\n')"; }
function shows(n, text) { return "(document.querySelectorAll('.qore-view').length > " + n + " ? " + screen(n) + " : '').includes(" + JSON.stringify(text) + ")"; }
function keys(names) {
    return act("pane", JSON.stringify(names) + ".forEach(key => document.querySelector('.qore-input').dispatchEvent(" +
        "new KeyboardEvent('keydown', { key, bubbles: true, cancelable: true })))");
}
// Text as an input method or a phone gives it, then Enter.
function enter(text) {
    return act("pane", "(() => { const i = document.querySelector('.qore-input'); i.value = " + JSON.stringify(text) + "; i.dispatchEvent(new Event('input', { bubbles: true })); })()")
        .then(function () { return keys(["Enter"]); });
}
// For press(): where a text is in a terminal, which has no elements for its buttons.
function inTerminal(text) {
    return "(() => { const w = document.createTreeWalker(document.querySelector('.qore-view'), 4); let t; while (t = w.nextNode()) { const i = t.data.indexOf('" + text + "');" +
        "if (i < 0) continue; const r = document.createRange(); r.setStart(t, i); r.setEnd(t, i + " + text.length + ");" +
        "return { scrollIntoView() {}, getBoundingClientRect: () => r.getBoundingClientRect() }; } })()";
}
var TERMINALS = {
    cli: [
        function () { return until("pane", shows(0, "[cli] />"), true, "cli: a prompt"); },
        function () { return until("pane", shows(0, "Tab completes"), true, "cli: and lines to try above it"); },
        function () { return enter("/config/user add name=eva role=operator"); },
        function () { return enter("/config/user print where role=operator"); },
        function () { return until("pane", "/ops .*operator[^]*eva .*operator/.test(" + screen(0) + ")", true, "cli: a new row in the table"); },
        function () { return enter("/config/device"); },
        function () { return until("pane", shows(0, "[cli] /config/device>"), true, "cli: the prompt says where it is"); },
        function () { return enter("set brightness=200"); },
        function () { return until("pane", shows(0, "failure"), true, "cli: a wrong value is refused"); },
        function () { return act("pane", "(() => { const i = document.querySelector('.qore-input'); i.value = 'resta'; i.dispatchEvent(new Event('input', { bubbles: true })); })()"); },
        function () { return keys(["Tab"]); },
        function () { return until("pane", shows(0, "/config/device> restart"), true, "cli: Tab completes"); },
        function () { return shot("cli"); },
        function () { return until("page", "document.getElementById('real').textContent", "In a terminal: qorejs examples/cli-admin.js", "cli: how it runs in a terminal"); }
    ],
    repl: [
        function () { return until("pane", shows(0, "Tab completes"), true, "repl: lines to try"); },
        function () { return enter("6 * 7"); },
        function () { return until("pane", "/^42$/m.test(" + screen(0) + ")", true, "repl: a line and its value"); },
        function () { return enter("page.level = 80; page.text = 'Hello'"); },
        function () { return until("pane", textOf("strong") + " + document.querySelector('progress').value", "Hello80", "repl: it changes the page"); },
        function () { return enter("nope"); },
        function () { return until("pane", shows(0, "Uncaught ReferenceError: nope"), true, "repl: an error"); },
        function () { return act("pane", "(() => { const i = document.querySelector('.qore-input'); i.value = 'page.lev'; i.dispatchEvent(new Event('input', { bubbles: true })); })()"); },
        function () { return keys(["Tab"]); },
        function () { return until("pane", shows(0, "> page.level"), true, "repl: Tab completes"); },
        function () { return shot("repl"); }
    ],
    thermostat: [
        function () { return until("page", STATE, "running", "thermostat: running"); },
        function () { return until("page", "[...document.querySelectorAll('.address, .name')].map(e => e.textContent).join()", "device.local/panel,wall panel,device.local/,phone,device.local/terminal,in the cellar", "thermostat: a panel, a phone and a terminal, each at its address"); },
        function () {
            users = {};
            return Promise.all(panes.map(function (session) {
                return evaluate(session, "__pane.location.pathname").then(function (path) { users[{ "/": "phone", "/panel": "panel", "/terminal": "cellar" }[path]] = session; });
            }));
        },
        function () { return act("panel", "document.querySelector('[aria-label=Warmer]').click()"); },
        function () { return until("phone", "document.getElementById('target').value", "21.5", "thermostat: a button on the panel moves the slider"); },
        function () { return act("phone", "(() => { const s = document.getElementById('target'); s.value = 25; s.dispatchEvent(new Event('input', { bubbles: true })); })()"); },
        function () { return until("panel", textOf(".row strong"), "25.0°", "thermostat: and the slider the panel"); },
        function () { return until("panel", "document.querySelector('.panel').classList.contains('hot') && " + textOf(".now + p"), "Heating", "thermostat: it heats"); },
        function () { return until("panel", "parseFloat(" + textOf(".now") + ") > 18.7", true, "thermostat: and gets warmer"); },
        // A browser draws nothing in a frame nobody sees.
        function () { return act("page", "document.querySelectorAll('iframe')[2].scrollIntoView({ block: 'center' })"); },
        function () { return until("cellar", shows(0, "Heating"), true, "thermostat: so says the terminal"); },
        function () { return evaluate(users.cellar, "['Tab', 'Enter'].forEach(key => document.querySelector('.qore-input').dispatchEvent(new KeyboardEvent('keydown', { key, bubbles: true, cancelable: true })))"); },
        function () { return until("phone", "document.getElementById('target').value", "25.5", "thermostat: and a button of it moves the slider"); },
        function () { return shot("thermostat"); },
        function () { return act("phone", "document.querySelector('[role=switch]').click()"); },
        function () { return until("panel", textOf(".now + p"), "Off", "thermostat: switched off"); },
        function () { clean("thermostat"); },
        // A link made from it opens the same three browsers.
        function () { return act("page", "packLink(new Map([...document.querySelectorAll('#files button')].map(b => { b.click(); return [b.textContent, document.getElementById('text').value]; })), 'thermostat').then(l => { location.hash = '#doc=' + l; })"); },
        function () { return until("page", STATE, "waiting", "thermostat: a link to it"); },
        function () { return pressPage("run"); },
        function () { return until("page", STATE + " + [...document.querySelectorAll('.address, .name')].map(e => e.textContent).join()", "runningdevice.local/panel,wall panel,device.local/,phone,device.local/terminal,in the cellar", "thermostat: with all three"); }
    ],
    terminal: [
        function () { return until("pane", shows(0, "mosquitto"), true, "terminal: the list of processes"); },
        function () { return keys(["ArrowDown", "Enter"]); },
        function () { return until("pane", textOf("code"), "qorejs /opt/app/logger.js", "terminal: Enter on the second line, and the page shows its command"); },
        function () { return until("pane", "/(started|ended) +\\w+ \\d+/.test(" + screen(1) + ")", true, "terminal: a process comes or goes"); },
        function () { return shot("terminal"); }
    ],
    gallery: [
        function () { return until("pane", shows(0, "qorejs TUI Gallery"), true, "gallery: drawn"); },
        function () { return shot("gallery"); },
        // The bar on a page that is not shown moves all the time. Nothing of it may be sent.
        function () { return sleep(300); },
        function () { return act("page", "document.querySelector('.traffic button').click()"); },
        function () { return sleep(1200); },
        function () { return until("page", "/then ↑ 0 B ↓ 0 B$/.test(" + TRAFFIC + ")", true, "gallery: no traffic while nothing moves"); },
        function () { return press(inTerminal("Inputs")); },
        function () { return until("pane", shows(0, "── TextEdit ──"), true, "gallery: a click on a button in it"); },
        function () { return keys(["Tab", "Tab", "Enter"]); },
        function () { return until("pane", shows(0, "── Table ──"), true, "gallery: and another one with the keyboard"); },
        function () { return shot("gallery-lists"); },
        function () { return keys(["Tab", "Enter"]); },
        function () { return until("pane", shows(0, "── Progress ──"), true, "gallery: and the next"); },
        function () { return shot("gallery-progress"); },
        // It quits with Ctrl+C, and by itself after two minutes. Not here.
        function () { return act("pane", "document.querySelector('.qore-input').dispatchEvent(new KeyboardEvent('keydown', { key: 'c', ctrlKey: true, bubbles: true, cancelable: true }))"); },
        function () { return until("page", OUTPUT, "Qt.quit(): there is nothing to end here, the document goes on.", "gallery: Ctrl+C ends nothing"); },
        function () { return keys(["Tab", "Enter"]); },
        function () { return until("pane", shows(0, "── Progress ──"), false, "gallery: and it goes on"); },
        function () { return until("page", "document.getElementById('real').textContent", "In a terminal: qorejs examples/tui/tui-gallery.qml", "gallery: how it runs in a terminal"); }
    ]
};
function ifTui(name) {
    return evaluate("", "document.documentElement.dataset.tui").then(function (tui) {
        if (tui !== "yes") return until("page", count("#examples a[href=\"#" + name + "\"]"), 0, name + ": not on a page without TUI");
        return TERMINALS[name].reduce(function (p, step) { return p.then(step); }, choose(name)).then(function () { clean(name); });
    });
}

var steps = [
    function () { return until("page", STATE, "running", "the first example runs"); },

    // hello
    function () { return until("pane", textOf("h1"), "Hello, world", "hello: rendered"); },
    function () { return until("page", "document.getElementById('text').value.includes('title: \"Hello, Wui\"')", true, "hello: its source is shown"); },
    function () { return button("Click me"); },
    function () { return until("pane", textOf(".count"), "1 click", "hello: a click"); },
    function () { return until("pane", "getComputedStyle(document.querySelector('main')).maxWidth", "544px", "hello: its stylesheet"); },
    function () { return until("pane", "(() => { try { return String(parent.document) } catch (e) { return e.name } })()",
                               "SecurityError", "a pane cannot reach the page"); },
    function () { return shot("hello"); },
    function () { return until("page", "/^Traffic: start [\\d.]+ KB, then ↑ \\d+ B ↓ \\d+ B$/.test(" + TRAFFIC + ")", true, "Traffic: the start, and what the click cost"); },
    function () { return act("page", "document.querySelector('.traffic > summary').click()"); },
    function () { return until("page", messages() + ".slice(-4).sort().join(' | ')", '↑ button clicked | ↓ button disabled: false | ↓ li text: "click #1" | ↓ span.count text: "1 click"', "Traffic: open, it says what was sent"); },
    function () { return until("page", messages() + "[0]", "↓ which elements and properties there are", "Traffic: from the first message on"); },
    function () { return shot("traffic"); },
    function () { return act("page", "document.querySelector('.traffic button').click()"); },
    function () { return until("page", "/then ↑ 0 B ↓ 0 B$/.test(" + TRAFFIC + ") && " + messages() + ".length", 0, "Traffic: Clear"); },
    function () { return act("pane", "(() => { const i = document.querySelector('#name'); i.value = 'Eva'; i.dispatchEvent(new Event('input', { bubbles: true })); })()"); },
    function () { return until("page", messages() + ".join(' | ')", '↑ input#name value: "Eva" | ↓ h1 text: "Hello, Eva"', "Traffic: input goes up, a text comes down"); },
    function () { return act("page", "document.querySelector('.messages summary').click()"); },
    function () { return until("page", "/^{\"t\":\"set\",\"id\":\\d+,.*}$/.test(document.querySelector('.messages details').lastChild.data)", true, "Traffic: and the message as it is"); },
    function () { return pressPage("run"); },
    function () { return until("pane", textOf(".count"), "0 clicks", "Run: a new instance"); },
    function () { return until("page", "document.querySelector('.traffic').open && " + messages() + ".pop()", "↓ the document is complete", "Traffic: stays open, and starts again"); },
    function () { return act("page", "document.querySelector('.traffic > summary').click()"); },
    function () { clean("hello"); },

    // todo: hash routes
    function () { return choose("todo"); },
    function () { return until("pane", count(".new-todo"), 1, "todo: rendered"); },
    // Before that it takes no input, and a visitor cannot be that quick.
    function () { return until("page", STATE, "running", "todo: running"); },
    function () { return type(".new-todo", "one"); },
    function () { return until("pane", count(".todo-list li"), 1, "todo: a first entry"); },
    function () { return type(".new-todo", "two"); },
    function () { return until("pane", count(".todo-list li"), 2, "todo: a second"); },
    function () { return click(".todo-list .toggle"); },
    function () { return until("pane", count(".todo-list li.completed"), 1, "todo: one is done"); },
    function () { return click(".filters a[href=\"#/active\"]"); },
    function () { return until("pane", count(".todo-list li"), 1, "todo: the filter"); },
    function () { return until("page", ADDRESS, "device.local/#/active", "todo: which is in the address"); },
    function () { return shot("todo"); },
    function () { return act("page", "document.querySelector('.back').click()"); },
    function () { return until("pane", count(".todo-list li"), 2, "todo: Back"); },
    function () { return until("page", "!document.querySelector('.forward').disabled && " + ADDRESS, "device.local/", "todo: the address follows"); },
    function () { clean("todo"); },

    // hooks: scripts of the example, /proc
    function () { return choose("hooks"); },
    function () { return until("pane", "JSON.parse(document.querySelector('canvas').dataset.points).length > 2", true, "hooks: samples come in"); },
    function () { return until("pane", "/mem [2-6]\\d%  tasks 1\\/12/.test(document.querySelector('.log').textContent)", true, "hooks: with made-up numbers"); },
    function () { return click("canvas"); },
    function () { return until("pane", "document.querySelector('.muted').textContent.startsWith('picked sample')", true, "hooks: a click on the chart arrives"); },
    function () { return press("[...document.querySelectorAll('button')].find(b => b.textContent === 'Copy')"); },
    function () { return until("pane", "document.querySelector('.toast').textContent.replace(/\\d+/, 'N')", "copied N characters", "hooks: Copy may write the clipboard"); },
    function () { return shot("hooks"); },
    function () { clean("hooks"); },

    // dashboard: path routes, a module's script, a hook that reads `location`
    function () { return choose("dashboard"); },
    function () { return until("pane", count(".gauge"), 2, "dashboard: rendered"); },
    function () { return until("pane", textOf("nav a.on"), "Overview", "dashboard: the current tab"); },
    function () { return shot("dashboard"); },
    function () { return act("page", "(t => { t.scrollTop = t.scrollHeight; t.scrollLeft = 10000; })(document.getElementById('text'))"); },
    function () { return until("page", "document.getElementById('text').scrollTop > 1000 && " + LAYERS, "same", "dashboard: the colours are at the end of the source, too"); },
    function () { return shot("dashboard-end"); },
    function () { return click("nav a[href=\"/processes\"]"); },
    function () { return until("pane", count("tbody tr"), 12, "dashboard: the process table"); },
    function () { return until("pane", textOf("nav a.on"), "Processes", "dashboard: the tab follows"); },
    function () { return until("page", ADDRESS, "device.local/processes", "dashboard: the address too"); },
    function () { return shot("processes"); },
    function () { return click("a[href=\"/proc/611\"]"); },
    function () { return until("pane", "[...document.querySelectorAll('button')].some(b => b.textContent === 'Kill…')", true, "dashboard: one process"); },
    function () { return button("Kill…"); },
    function () { return until("pane", count("dialog[open]"), 1, "dashboard: the dialog"); },
    function () { return button("Kill"); },
    function () { return until("pane", "document.querySelector('.notice').textContent.includes('refused to kill pid 611')", true, "dashboard: there is nothing to kill"); },
    function () { clean("dashboard"); },

    // --- the playground ---
    function () { return choose("hello"); },
    function () { return until("pane", textOf("h1"), "Hello, world", "back to hello"); },
    function () { return replace("'Hello, '", "Good day, "); },
    function () { return replace("': \"Hello, \"'", ': "Good day, "'); },
    function () { return until("page", "document.getElementById('reset').hidden", false, "a change can be taken back"); },
    function () { return until("page", LAYERS, "same", "the colours have it"); },
    function () { return until("page", kinds("import Wui\nPage {\n  property int n: a / 2 / b // it's\n  text: /[/\"]/.test('x') ? `y` : 1", "a.qml"),
                               "keyword import|type Wui|type Page|keyword property|type int|property n|number 2|comment // it's|property text|string /[/\"]/|string 'x'|string `y`|number 1", "in a document"); },
    function () { return until("page", kinds("a:hover, #add { color: #add; --x: -.5rem !important } /* {", "a.css"),
                               "property color|number #add|property --x|number -.5rem|keyword !important|comment /* {", "in a stylesheet"); },
    function () { return until("page", "['/*', '\"', '`', '= /[', 'a.', 'a:', '#', ' ', '\\\\'].every(s => ['a.qml', 'a.css'].every(file => { const text = s.repeat(100000 / s.length), t0 = performance.now();" +
                                       "return highlight(text, file).map(p => p[1]).join('') === text && performance.now() - t0 < 1000; }))", true, "and no text takes long"); },
    function () { return act("page", "document.getElementById('text').dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter', ctrlKey: true }))"); },
    function () { return until("pane", textOf("h1"), "Good day, world", "Ctrl+Enter runs it"); },
    function () { return act("page", "document.querySelectorAll('#files button')[1].click()"); },
    function () { return replace("/34rem/", "20rem"); },
    function () { return until("page", LAYERS, "same", "the other file has its own colours"); },
    function () { return pressPage("run"); },
    function () { return until("pane", "getComputedStyle(document.querySelector('main')).maxWidth", "320px", "the stylesheet can be changed, too"); },
    function () { return shot("changed"); },

    // It waits when it comes back, here and after a reload.
    function () { return choose("todo"); },
    function () { return until("pane", count(".new-todo"), 1, "another example runs by itself"); },
    function () { return act("page", "document.getElementById('text').focus()"); },
    function () { return act("page", "document.getElementById('text').dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter', ctrlKey: true }))"); },
    function () { return until("page", STATE, "running", "and again"); },
    function () { return until("page", "document.activeElement.id", "text", "with the cursor where it was"); },
    function () { return choose("hello"); },
    function () { return until("page", STATE, "waiting", "a changed one waits"); },
    function () { return reload("#hello"); },
    function () { return until("page", STATE, "waiting", "after a reload as well"); },
    function () { return until("page", "/^Your changes/.test(" + STATUS + ") && document.getElementById('text').value.includes('Good day') && " + count("iframe"), 0, "with the changes, and nothing runs"); },
    function () { return shot("waiting"); },

    // A link carries it.
    function () { return act("page", "navigator.clipboard.writeText = (t) => { window.link = t; return Promise.resolve(); }"); },
    function () { return pressPage("copy"); },
    function () { return until("page", "document.getElementById('copy').textContent", "Copied", "Copy link"); },
    function () { return evaluate("", "link").then(function (l) { link = l; say(l.indexOf(site) === 0 && /#doc=[\w-]+$/.test(l), "the link", l); }); },
    function () { return pressPage("reset"); },
    function () { return until("pane", textOf("h1"), "Hello, world", "Reset: the original runs"); },
    function () { return until("page", "localStorage.length", 0, "and nothing is kept"); },
    function () { return reload(link.slice(link.indexOf("#"))); },
    function () { return until("page", STATE, "waiting", "a document from a link waits"); },
    function () { return until("page", "/^This document came/.test(" + STATUS + ") && " + count("iframe"), 0, "and says so"); },
    function () { return shot("link"); },
    function () { return pressPage("run"); },
    function () { return until("pane", textOf("h1"), "Good day, world", "Run starts it"); },
    function () { return until("pane", "getComputedStyle(document.querySelector('main')).maxWidth", "320px", "with its stylesheet"); },
    function () { clean("the playground"); },
    function () { return reload(link.slice(link.indexOf("#"), -20)); },
    function () { return until("page", ERROR, "This link is damaged, perhaps it was cut off on its way.", "half a link"); },
    function () { return choose("hello"); },
    function () { return until("pane", textOf("h1"), "Hello, world", "and on to an example"); },

    // What a document prints, with places to go to.
    function () { return replace("'page.clicks++;'", "console.log('one', page.clicks); page.clicks = nothing;"); },
    function () { return pressPage("run"); },
    function () { return until("page", STATE, "running", "a document with an error in a handler"); },
    function () { return until("pane", textOf(".count"), "0 clicks", "runs"); },
    function () { return button("Click me"); },
    function () { return until("page", "/^one 0hello\\.qml:\\d+: ReferenceError: nothing is not defined/.test(" + OUTPUT + ")", true, "and says what happens"); },
    function () { return act("page", "document.querySelectorAll('#files button')[1].click()"); },
    function () { return act("page", "document.querySelector('#output button').click()"); },
    function () { return until("page", "(t => t.value.slice(t.selectionStart, t.selectionEnd))(document.getElementById('text')).includes('nothing')", true, "with the way to it"); },
    function () { return shot("output"); },
    function () { return pressPage("reset"); },
    function () { return choose("hooks"); },
    function () { return until("page", STATE, "running", "hooks again"); },
    function () { return act("page", "document.querySelectorAll('#files button')[1].click()"); },
    function () { return replace("'this.stick = true;'", "this.stick = missing;"); },
    function () { return pressPage("run"); },
    function () { return until("page", "document.querySelectorAll('#output button').length > 0 && " + OUTPUT, "Wui hook mounted: hooks.js:13 ReferenceError: missing is not defined", "an error in a script of the page"); },
    function () { return pressPage("reset"); },
    function () { return until("page", STATE, "running", "hooks as it was"); },
    function () { problems = []; },

    // A document that does not compile, and the one after it.
    function () {
        return call("", "Page.addScriptToEvaluateOnNewDocument", { source:
            "if (self === top) { const real = fetch; window.fetch = (url) => /todo\\.qml/.test(url)" +
            " ? Promise.resolve(new Response('import Wui\\nPage {\\n    Nope {}\\n}\\n')) : real(url); }" });
    },
    function () { return call("", "Page.navigate", { url: site + "?again#todo" }); },
    function () { return until("page", STATE, "error", "a broken document"); },
    function () { return until("page", "document.getElementById('error').textContent", "todo.qml:3 Nope is not a type", "says where it is broken"); },
    function () { return shot("error"); },
    function () { return choose("hello"); },
    function () { return until("page", STATE, "running", "and the next one runs"); },
    function () { return until("pane", textOf("h1"), "Hello, world", "as it should"); },
    function () { clean("and it"); },

    // --- two users: two panes, one shared document ---
    function () { return choose("poll"); },
    function () { return until("page", STATE, "running", "poll: running"); },
    function () { return findUsers("main > p"); },
    // "0 votes, you are ada"
    function () { Object.keys(users).forEach(function (text) { users[text.split(" ").pop()] = users[text]; }); },
    function () { return until("page", "document.getElementById('command').textContent", "qorejs --serve-web examples/wui/poll/app.qml --web-root examples/wui/poll/web --shared-state examples/wui/poll/poll.qml", "poll: how to start it"); },
    function () { return act("ada", "document.querySelector('button').click()"); },
    function () { return until("ben", "[...document.querySelector('button').children].map(e => e.textContent).join() + document.querySelector('.bar').style.width", "Pizza,ada,100%", "poll: ben sees the vote of ada"); },
    function () { return act("ben", "document.querySelectorAll('button')[1].click()"); },
    function () { return until("ada", "[...document.querySelectorAll('.bar')].map(b => b.style.width).join()", "50%,50%,0%", "poll: ada sees the one of ben"); },
    function () { return until("ada", "[...document.querySelectorAll('button')].map(b => b.getAttribute('aria-pressed')).join()", "true,false,false", "poll: each knows their own"); },
    function () { return shot("poll"); },
    function () { clean("poll"); },
    function () { return choose("tickets"); },
    function () { return until("page", STATE, "running", "two users: running"); },
    function () { return until("page", "[...document.querySelectorAll('.pane .name')].map(u => u.textContent).join()", "ada,ben", "the page says whose browser is which"); },
    function () { return findUsers("header .user"); },
    function () { return until("ada", count(".tickets li"), 2, "ada has the list"); },
    function () { return until("ben", count(".tickets li"), 2, "and ben"); },
    function () { return shot("tickets"); },
    function () { return press("document.querySelector('a[href=\"/new\"]')", "ada", 0); },
    function () { return until("ada", "document.activeElement.id", "heading", "ada writes a new one"); },
    function () { return act("ada", "['heading', 'body'].forEach(id => { const f = document.getElementById(id); f.value = 'The bell rings twice'; f.dispatchEvent(new Event('input', { bubbles: true })); })"); },
    function () { return button("Create", "ada"); },
    function () { return until("ada", textOf("h2"), "The bell rings twice", "which gets a page of its own"); },
    function () { return until("page", "[...document.querySelectorAll('.address')].map(a => a.textContent).join(' ')", "app.example/ticket/4 app.example/", "each browser has its address"); },
    function () { return until("ben", textOf(".tickets li a"), "The bell rings twice", "ben sees it in the list"); },
    function () { return act("page", "document.querySelector('.traffic > summary').click()"); },
    function () { return until("page", "[...document.querySelectorAll('.traffic')].map(t => t.open).join()", "true,true", "Traffic: opens for both"); },
    function () { return until("page", messages("ben") + ".some(m => m === '↓ new a: \"The bell rings twice\"') && !" + messages("ben") + ".some(m => /^↑ .* clicked/.test(m))", true, "Traffic: ben got the ticket and did nothing for it"); },
    function () { return act("ben", "document.querySelector('.tickets li a').click()"); },
    function () { return until("ben", textOf("h2"), "The bell rings twice", "and opens it"); },
    function () { return until("ben", "[...document.querySelectorAll('button')].filter(b => b.offsetParent && b.textContent === 'Edit').length", 0, "but cannot change it"); },
    function () { return act("ben", "(() => { const f = document.getElementById('comment'); f.value = 'Only on Sundays.'; f.dispatchEvent(new Event('input', { bubbles: true })); })()"); },
    function () { return button("Add comment", "ben"); },
    function () { return until("ada", textOf(".comments li .text"), "Only on Sundays.", "ada sees the comment of ben"); },
    function () { return shot("comment"); },
    function () { return act("page", "document.querySelector('.traffic > summary').click()"); },
    function () { clean("two users"); },
    function () { return ifTui("thermostat"); },
    function () { return act("page", "packLink(new Map([['app.qml', 'x']]), 'gone').then(l => { location.hash = '#doc=' + l; })"); },
    function () { return until("page", ERROR, "This link was made with another version of this page.", "a link from another version"); },
    function () { return choose("settings"); },
    function () { return until("page", STATE + " + document.querySelectorAll('iframe').length", "running1", "settings: running, in one browser"); },
    function () { return until("pane", "document.querySelector('fieldset').disabled && document.querySelector('.main').disabled", true, "settings: no fixed address, nothing to save"); },
    function () { return act("pane", "document.getElementById('dhcp').click()"); },
    function () { return until("pane", "document.querySelector('fieldset').disabled", false, "settings: a fixed address"); },
    function () { return type("#gateway", "10.0.0.1"); },
    function () { return until("pane", textOf("[role=status]"), "2 changes", "settings: two changes"); },
    // By hand, which takes the cursor out of the field that is wrong.
    function () { return press("document.querySelector('.main')"); },
    function () { return until("pane", textOf("#gateway-error") + " + document.activeElement.id", "Not in the same network as the address.gateway", "settings: what is wrong, and the cursor is there"); },
    function () { return until("pane", "(() => { const e = document.getElementById('gateway-error').getBoundingClientRect(), b = document.querySelector('.actions').getBoundingClientRect(); return e.top >= 0 && e.bottom <= b.top && b.bottom <= innerHeight + 1; })()", true, "settings: the message and the buttons are in sight"); },
    function () { return shot("settings"); },
    function () { return type("#gateway", "192.168.1.254"); },
    function () { return until("pane", "document.getElementById('gateway-error').offsetHeight", 0, "settings: corrected"); },
    function () { return button("Save"); },
    function () { return until("pane", textOf("[role=status]"), "Saved. The network restarts.", "settings: saved"); },
    function () { return until("pane", textOf("[role=status]") + " + document.getElementById('gateway').value", "192.168.1.254", "settings: and restarted"); },
    function () { clean("settings"); },
    function () { return choose("cli-admin"); },
    function () { return until("page", STATE + " + document.querySelector('.address').textContent", "runningdevice.local/#/config/user", "admin page: running, at the users"); },
    function () { return until("pane", USERS, "root,ops,guest", "admin page: the users"); },
    function () { return until("pane", "getComputedStyle(document.querySelector('.cliweb-body')).display !== 'block' && document.styleSheets.length", 2, "admin page: with the stylesheet of CliWeb and its own"); },
    function () { return shot("cli-admin"); },
    function () { return button("add"); },
    function () { return until("pane", "!!document.querySelector('.cliweb-form [name=name]')", true, "admin page: a form from the schema"); },
    function () { return type(".cliweb-form [name=name]", "alice"); },
    function () { return click(".cliweb-submit"); },
    function () { return until("pane", USERS, "root,ops,guest,alice", "admin page: a new user"); },
    function () { return act("pane", "[...document.querySelectorAll('.cliweb-nav a')].find(a => a.textContent === 'interface').click()"); },
    function () { return until("pane", USERS, "lo,eth0,wlan0", "admin page: the network interfaces"); },
    function () { return until("page", "document.querySelector('.address').textContent", "device.local/#/net/interface", "admin page: and their address"); },
    function () { return act("pane", "[...document.querySelectorAll('.cliweb-nav a')].find(a => a.textContent === 'mounts').click()"); },
    function () { return until("pane", USERS, "/,/proc,/sys,/tmp,/data", "admin page: what is mounted"); },
    function () { clean("admin page"); },
    // --- terminals, if the engine has TUI (packaging/yoga-wasm.sh) ---
    function () { return ifTui("cli"); },
    function () { return ifTui("repl"); },
    function () { return ifTui("terminal"); },
    function () { return ifTui("gallery"); },

    function () { return choose("field-log"); },
    function () { return until("page", STATE, "running", "field log: running"); },
    function () { return until("pane", textOf(".state"), "position granted · available", "field log: there is a position"); },
    function () { return button("Start tracking"); },
    function () { return until("pane", "document.querySelectorAll('tbody tr').length >= 3", true, "field log: a ride, a point every 10 metres"); },
    function () { return type(".bar input", "a bench"); },
    function () { return until("pane", "[...document.querySelectorAll('tr.marked td')].map(t => t.textContent).pop()", "a bench", "field log: a note"); },
    function () { return shot("field-log"); },
    function () { return button("Stop tracking"); },
    function () { return until("pane", "[...document.querySelectorAll('button')].some(b => b.textContent === 'Start tracking')", true, "field log: stopped"); },
    // The visitor's own position is out of reach, also for a document that looks for it, and
    // also when the visitor lets this page have it.
    function () { return call("", "Browser.grantPermissions", { permissions: ["geolocation"] }); },
    function () { return call("", "Emulation.setGeolocationOverride", { latitude: 1, longitude: 2, accuracy: 3 }); },
    function () { return until("page", REAL_POSITION, "found", "the page itself could have a position"); },
    function () { return until("pane", REAL_POSITION, 1, "field log: but no example gets it"); },
    function () { clean("field log"); },
    function () { return choose("tickets"); },
    function () { return until("page", STATE, "running", "back to the tickets"); },
    // The shared document is a file like the others, also in a link.
    function () { return act("page", "[...document.querySelectorAll('#files button')].find(b => b.textContent === 'tickets.qml').click()"); },
    function () { return replace("'The front door does not close'", "The back door is open"); },
    function () { return pressPage("run"); },
    function () { return until("page", STATE, "running", "a changed shared document"); },
    function () { return findUsers("header .user"); },
    function () { return until("ben", "document.querySelector('.tickets').textContent.includes('The back door is open')", true, "is what both have"); },
    function () { return until("ben", count(".tickets li"), 2, "from the start"); },
    function () { return act("page", "navigator.clipboard.writeText = (t) => { window.link = t; return Promise.resolve(); }"); },
    function () { return pressPage("copy"); },
    function () { return until("page", "document.getElementById('copy').textContent", "Copied", "Copy link"); },
    function () { return evaluate("", "link").then(function (l) { link = l; }); },
    function () { return pressPage("reset"); },
    function () { return reload(link.slice(link.indexOf("#"))); },
    function () { return until("page", STATE, "waiting", "a link with a shared document waits"); },
    function () { return pressPage("run"); },
    function () { return until("page", STATE, "running", "and runs"); },
    function () { return findUsers("header .user"); },
    function () { return until("ada", "document.querySelector('.tickets').textContent.includes('The back door is open')", true, "for two users as well"); },
    function () { return act("page", "[...document.querySelectorAll('#files button')].find(b => b.textContent === 'tickets.qml').click()"); },
    function () { return replace("'signal changed(int id)'", "signal changed(int id"); },
    function () { return pressPage("run"); },
    function () { return until("page", STATE, "error", "a broken shared document"); },
    function () { return until("page", "/^could not load tickets\\.qml: tickets\\.qml:\\d+ /.test(" + ERROR + ") && " + count("iframe"), 0, "says where"); },
    function () { return shot("shared-error"); },
    function () { return pressPage("reset"); },
    function () { clean("the shared document"); },

    // Without an engine.
    function () { return call("", "Network.enable"); },
    function () { return call("", "Network.setBlockedURLs", { urls: ["*qorejs.wasm"] }); },
    function () { return call("", "Page.navigate", { url: site + "?blocked" }); },
    function () { return until("page", STATE, "error", "no engine"); },
    function () { return until("page", "/^The engine does not run: .*Reload/.test(document.getElementById('error').textContent)", true, "says so"); },
    function () { return shot("blocked"); },
    function () { return choose("todo"); },
    function () { return until("page", "document.getElementById('text').value.includes('Nope')", true, "the source can be read all the same"); },
    function () { return until("page", STATE, "error", "and it still says so"); }
];

setTimeout(function () { print("FAIL: too slow"); finish(1); }, 90000);
ws.error.connect(function (e) { print("FAIL: websocket: " + e); finish(1); });
ws.connected.connect(function () {
    listen("");
    var width = Number(Sys.getenv("WIDTH") || 1400);
    call("", "Emulation.setDeviceMetricsOverride", { width: width, height: Number(Sys.getenv("HEIGHT") || 1000),
                                                     deviceScaleFactor: 1, mobile: width < 600 })
    .then(function () {
        return call("", "Emulation.setEmulatedMedia", { features: [
            { name: "prefers-color-scheme", value: Sys.getenv("DARK") ? "dark" : "light" }] });
    })
    // The clipboard wants a page that is in front.
    .then(function () { return call("", "Emulation.setFocusEmulationEnabled", { enabled: true }); })
    .then(function () { return call("", "Page.enable"); })
    .then(function () { return call("", "Target.setAutoAttach", { autoAttach: true, waitForDebuggerOnStart: false, flatten: true }); })
    .then(function () { return call("", "Page.navigate", { url: site }); })
    .then(function () { return steps.reduce(function (before, step) { return before.then(step); }, Promise.resolve()); })
    .then(function () { finish(failed ? 1 : 0); }, function (e) { print("FAIL: " + e.message); finish(1); });
});
ws.open(wsUrl, {});
