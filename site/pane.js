// The browser tab of an example (plans/034-wui-github-pages.md §4): wui.js as a server
// would send it, with a MessagePort to the page around it instead of a WebSocket.
//
// The iframe is sandboxed without allow-same-origin, since a document may come from
// anybody: it can reach neither the page nor what is stored for this site. Such a frame
// cannot change its own address, so the example gets a made-up one with a history.
//
// The page sends { files: { name: text }, address } with the port, once. On the port:
//   to the page    { frame }  { address, back, forward }  { status }  { output }
//   from the page  { frame }  { go: -1 | 1 }
(function () {
    "use strict";
    const VERSION = new URL(document.currentScript.src).search;     // as in site.js

    // `location` and `history` of a tab that shows `address`, such as "device.local/panel".
    function makeTab(address, tell) {
        const entries = [new URL("http://" + address)];
        let at = 0;
        const location = {};
        ["href", "origin", "protocol", "host", "hostname", "port", "pathname", "search", "hash"].forEach((part) => {
            Object.defineProperty(location, part, { get: () => entries[at][part], enumerable: true });
        });
        function moved() {
            const here = entries[at];
            tell({ address: here.host + here.pathname + here.search + here.hash,
                   back: at > 0, forward: at < entries.length - 1 });
        }
        const history = {
            state: null,
            pushState: (state, title, url) => {
                entries.splice(++at, Infinity, new URL(url, entries[at - 1]));
                moved();
            },
            replaceState: (state, title, url) => {
                entries[at] = new URL(url, entries[at]);
                moved();
            },
            go: (n) => setTimeout(() => {
                if (!n || !entries[at + n]) return;
                const hash = location.hash;
                at += n;
                moved();
                dispatchEvent(new PopStateEvent("popstate"));
                if (location.hash !== hash) dispatchEvent(new HashChangeEvent("hashchange"));
            }),
            back: () => history.go(-1),
            forward: () => history.go(1)
        };
        moved();
        return { location, history };
    }

    // Where the example's own stylesheets and scripts come from: the text the page has. A
    // script sees the made-up address, too, which a <script src> could not be given.
    function assetsOf(files, tab) {
        window.__pane = tab;
        const made = new Map();
        return (url) => {
            if (/^\/?_qore\//.test(url)) return url.replace(/^\/?_qore\//, "../") + VERSION;    // a module's
            const name = url.replace(/^\//, "");
            if (!Object.hasOwn(files, name)) return name;
            if (!made.has(name)) {
                const script = name.endsWith(".js");
                const text = !script ? files[name]
                    : "(function (location, history) {" + files[name] +
                      "\n}).call(window, __pane.location, __pane.history);\n//# sourceURL=" + name;
                made.set(name, URL.createObjectURL(
                    new Blob([text], { type: script ? "text/javascript" : "text/css" })));
            }
            return made.get(name);
        };
    }

    // The browser would leave this page for the address of a link.
    function keepLinks(tab) {
        document.addEventListener("click", (e) => {
            const link = e.target.closest("a[href]");
            if (!link || e.defaultPrevented) return;
            e.preventDefault();
            const href = link.getAttribute("href");
            if (!href.startsWith("#") || href === tab.location.hash) return;
            tab.history.pushState(null, "", href);
            dispatchEvent(new HashChangeEvent("hashchange"));
        });
    }

    // An example that starts must not take the cursor out of the source. Chrome refuses that by
    // itself in newer versions (159 does, 156 does not).
    function keepFocusOut() {
        const focus = HTMLElement.prototype.focus;
        HTMLElement.prototype.focus = function (options) {
            const used = navigator.userActivation && navigator.userActivation.hasBeenActive;
            if (used || document.hasFocus()) focus.call(this, options);
        };
    }

    // What scripts print and what goes wrong in them, for the page. It stays on the
    // console, too. An error is one line here: "hooks.js:16 ReferenceError: ...".
    function report(tell) {
        const textOf = (value) => {
            const place = value instanceof Error && /([\w.-]+\.js:\d+):\d+/.exec(value.stack);
            return (place ? place[1] + " " : "") + String(value);
        };
        ["log", "info", "warn", "error"].forEach((level) => {
            const print = console[level];
            console[level] = (...values) => {
                print.apply(console, values);
                tell({ output: values.map(textOf).join(" ") });
            };
        });
        addEventListener("error", (e) => {
            if (e.message) tell({ output: e.filename.split("/").pop() + ":" + e.lineno + " " + e.message });
        });
        addEventListener("unhandledrejection", (e) => tell({ output: textOf(e.reason) }));
    }

    function open(port, files, address) {
        report((message) => port.postMessage(message));
        const tab = makeTab(address, (message) => port.postMessage(message));
        keepLinks(tab);
        keepFocusOut();
        let socket = null;
        function Socket() {
            socket = this;
            this.send = (text) => port.postMessage({ frame: text });
            this.close = () => {};
        }
        port.onmessage = (e) => {
            if (e.data.go) tab.history.go(e.data.go);
            else if (socket && socket.onmessage) socket.onmessage({ data: e.data.frame });
        };
        const app = Wui.connect({
            root: document.getElementById("wui"), url: "in-page", WebSocket: Socket,
            asset: assetsOf(files, tab),
            window: {
                location: tab.location, history: tab.history,
                addEventListener: (type, f) => addEventListener(type, f),
                removeEventListener: (type, f) => removeEventListener(type, f),
                matchMedia: (query) => matchMedia(query)
            }
        });
        app.on("status", (status) => port.postMessage({ status }));
        port.postMessage({ status: "connected" });
    }

    addEventListener("message", function first(e) {
        if (e.source !== parent || !e.ports[0]) return;
        removeEventListener("message", first);
        open(e.ports[0], e.data.files, e.data.address);
    });
})();
